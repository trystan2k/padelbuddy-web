#include "adapters/esp_ble_hid_driver.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "adapters/ccc_decode.h"
#include "adapters/fault_codes.h"
#include "adapters/keyboard_report_map.h"
#include "adapters/peer_id.h"
#include "esp_bt.h"
#include "esp_bt_device.h"
#include "esp_bt_main.h"
#include "esp_gap_ble_api.h"
#include "esp_gatt_defs.h"
#include "esp_gatts_api.h"
#include "esp_hid_common.h"
#include "esp_hidd.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs_flash.h"

namespace padel::firmware {

namespace {

constexpr const char* kTag = "padel-ble";
constexpr std::size_t kPeerChars = kPeerIdChars;
constexpr int kMaxBonds = 4;  // one is authorized; the rest is headroom for stale entries
constexpr UBaseType_t kEventQueueDepth = 16;
constexpr std::int64_t kInitTimeoutUs = 5'000'000;

// What a stack callback posts. Fixed size and trivially copyable: no allocation in callbacks.
struct RawEvent {
  DriverEvent::Kind kind = DriverEvent::Kind::Ready;
  char peer[kPeerChars] = {};
  bool newBond = false;
  bool supported = true;
  std::uint32_t token = 0;
  bool ok = false;
  const char* code = "";
};

struct SendJob {
  std::uint32_t token;
  std::uint32_t generation;  // the connection it was queued for
  std::uint8_t report[hid_v2::kReportLength];
};

Address toAddress(const std::uint8_t* bytes) {
  Address a;
  std::memcpy(a.data(), bytes, a.size());
  return a;
}

BondAddresses addressesOf(const esp_ble_bond_dev_t& entry) {
  BondAddresses b;
  b.stackAddress = toAddress(entry.bd_addr);
  b.pidKeyPresent = (entry.bond_key.key_mask & ESP_LE_KEY_PID) != 0;
  b.staticAddress = toAddress(entry.bond_key.pid_key.static_addr);
  return b;
}

// The one place a peer id is made, for a live link and for a stored bond alike: from the identity
// address (peer_id.h). No allocation: stack callbacks use it.
void peerChars(const BondAddresses& bond, char (&out)[kPeerChars]) { formatPeerId(identityAddress(bond), out); }

// Bond list into a caller buffer. Returns how many entries were read.
int readBonds(esp_ble_bond_dev_t (&list)[kMaxBonds]) {
  int n = esp_ble_get_bond_device_num();
  if (n <= 0) {
    return 0;
  }
  n = n < kMaxBonds ? n : kMaxBonds;
  if (esp_ble_get_bond_device_list(&n, list) != ESP_OK) {
    return 0;
  }
  return n;
}

// The stored bond for a live address, which may be the stack address or the identity address.
bool findBond(const std::uint8_t* address, BondAddresses* found) {
  esp_ble_bond_dev_t list[kMaxBonds];
  const int n = readBonds(list);
  const Address wanted = toAddress(address);
  for (int i = 0; i < n; ++i) {
    const BondAddresses bond = addressesOf(list[i]);
    if (bondHasAddress(bond, wanted)) {
      if (found != nullptr) {
        *found = bond;
      }
      return true;
    }
  }
  return false;
}

bool bondListContains(const std::uint8_t* address) { return findBond(address, nullptr); }

// Removes every bond. Used only for a bond made by a connection that never became usable, at a
// time the policy guarantees no other bond exists (a new pairing only opens with none).
void removeAllBonds() {
  esp_ble_bond_dev_t list[kMaxBonds];
  const int n = readBonds(list);
  for (int i = 0; i < n; ++i) {
    esp_ble_remove_bond_device(list[i].bd_addr);
  }
}

}  // namespace

struct EspBleHidDriver::Impl {
  QueueHandle_t events = nullptr;
  QueueHandle_t sendQueue = nullptr;
  esp_hidd_dev_t* dev = nullptr;
  char name[24] = {};
  std::uint16_t hidGattsIf = ESP_GATT_IF_NONE;

  std::atomic<bool> connected{false};
  std::atomic<bool> pairingAllowed{false};
  std::atomic<bool> wantAdvertising{false};
  std::atomic<bool> lostLink{false};
  std::atomic<AdvertisingMode> mode{AdvertisingMode::Bonded};
  std::atomic<std::uint32_t> generation{0};  // bumped at every connect and disconnect
  std::atomic<bool> readySeen{false};
  std::atomic<bool> initFailureSeen{false};
  std::int64_t initStartUs = 0;
  bool initStarted = false;

  // One connection's security state, written by the stack callbacks.
  std::mutex mu;
  std::uint8_t connAddress[6] = {};
  bool hasConnection = false;
  bool hadBondAtConnect = false;
  bool authOk = false;
  SubscriptionSet subscriptions;  // input-report descriptors the host has switched on
  bool securedPosted = false;
  RawEvent secured;

  void post(const RawEvent& event) {
    if (events == nullptr || xQueueSend(events, &event, 0) != pdTRUE) {
      // A full queue must never hide a link loss: the flag is read after the queue drains.
      if (event.kind == DriverEvent::Kind::Disconnected || event.kind == DriverEvent::Kind::SecurityFailed) {
        lostLink.store(true);
      }
    }
  }
  void post(DriverEvent::Kind kind) {
    RawEvent e;
    e.kind = kind;
    post(e);
  }
  void postInitFailed() {
    RawEvent e;
    e.kind = DriverEvent::Kind::InitFailed;
    e.code = fault::kHidStack;
    initFailureSeen.store(true);
    post(e);
  }

  // Usable means encrypted (the CCC write needs encryption) and the host subscribed to input.
  void maybePostSecured() {
    RawEvent ready;
    {
      std::lock_guard<std::mutex> lock(mu);
      if (!authOk || !subscriptions.any() || securedPosted) {
        return;
      }
      securedPosted = true;
      ready = secured;
    }
    post(ready);
  }

  void startAdvertisingNow();
  void sendLoop();
};

namespace {

EspBleHidDriver::Impl* g_impl = nullptr;

const std::uint8_t kHidServiceUuid128[] = {0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x80,
                                           0x00, 0x10, 0x00, 0x00, 0x12, 0x18, 0x00, 0x00};

// Open advertising is general-discoverable; the bonded-only reconnect advertisement is not,
// so a new host never sees the watch outside the pairing window.
esp_ble_adv_data_t advData(AdvertisingMode mode) {
  esp_ble_adv_data_t data = {};
  data.set_scan_rsp = false;
  data.include_name = true;
  data.include_txpower = true;
  data.min_interval = 0x0006;
  data.max_interval = 0x0010;
  data.appearance = ESP_HID_APPEARANCE_KEYBOARD;
  data.service_uuid_len = sizeof(kHidServiceUuid128);
  data.p_service_uuid = const_cast<std::uint8_t*>(kHidServiceUuid128);
  data.flag = mode == AdvertisingMode::Open ? (ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT)
                                            : ESP_BLE_ADV_FLAG_BREDR_NOT_SPT;
  return data;
}

esp_ble_adv_params_t advParams() {
  esp_ble_adv_params_t params = {};
  params.adv_int_min = 0x20;
  params.adv_int_max = 0x30;
  params.adv_type = ADV_TYPE_IND;
  params.own_addr_type = BLE_ADDR_TYPE_PUBLIC;
  params.channel_map = ADV_CHNL_ALL;
  params.adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY;
  return params;
}

void gapEvent(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t* param) {
  EspBleHidDriver::Impl* s = g_impl;
  if (s == nullptr) {
    return;
  }
  switch (event) {
    case ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT:
      if (s->wantAdvertising.load()) {
        esp_ble_adv_params_t params = advParams();
        if (esp_ble_gap_start_advertising(&params) != ESP_OK) {
          s->wantAdvertising.store(false);
          s->post(DriverEvent::Kind::AdvertisingEnded);
        }
      }
      break;
    case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
      if (param->adv_start_cmpl.status != ESP_BT_STATUS_SUCCESS) {
        s->wantAdvertising.store(false);
        s->post(DriverEvent::Kind::AdvertisingEnded);
      }
      break;
    case ESP_GAP_BLE_SEC_REQ_EVT: {
      // A pairing request: only inside the window, or from the bonded host itself.
      const bool accept = s->pairingAllowed.load() || bondListContains(param->ble_security.ble_req.bd_addr);
      esp_ble_gap_security_rsp(param->ble_security.ble_req.bd_addr, accept);
      if (!accept) {
        ESP_LOGW(kTag, "pairing request refused outside the window");
      }
      break;
    }
    case ESP_GAP_BLE_NC_REQ_EVT:
      // IO capability is none, so this should never arrive; never confirm a comparison blind.
      esp_ble_confirm_reply(param->ble_security.key_notif.bd_addr, false);
      break;
    case ESP_GAP_BLE_AUTH_CMPL_EVT: {
      const esp_ble_auth_cmpl_t& auth = param->ble_security.auth_cmpl;
      if (!auth.success) {
        ESP_LOGW(kTag, "security failed, reason 0x%x", static_cast<unsigned>(auth.fail_reason));
        s->post(DriverEvent::Kind::SecurityFailed);
        break;
      }
      RawEvent ready;
      ready.kind = DriverEvent::Kind::Secured;
      // The authentication reports the stack's address for the device. The identity address is
      // in the stored bond (identity key), so look the bond up and name the host from that, the
      // same way bondedPeer() does. No bond found yet: the stack address.
      BondAddresses live;
      live.stackAddress = toAddress(auth.bd_addr);
      findBond(auth.bd_addr, &live);
      peerChars(live, ready.peer);
      bool hadBond;
      {
        std::lock_guard<std::mutex> lock(s->mu);
        hadBond = s->hadBondAtConnect;
      }
      ready.newBond = !hadBond;
      // Encrypted and bonded. If the stack's bond list does not name this address the way the
      // authentication did, the controller's bond check fails and the host is refused and its
      // bond purged (see BleHidTransport::removeNewBond); a lab item to confirm they agree.
      ready.supported = (auth.auth_mode & ESP_LE_AUTH_BOND) != 0 || bondListContains(auth.bd_addr);
      if (!ready.supported) {
        s->post(ready);  // encrypted but not bonded: the controller rejects it at once
        break;
      }
      s->pairingAllowed.store(false);  // this window is used up
      {
        std::lock_guard<std::mutex> lock(s->mu);
        s->authOk = true;
        s->secured = ready;
      }
      s->maybePostSecured();
      break;
    }
    default:
      break;
  }
}

// Sees the GATT server events first for what esp_hidd does not report (the connected
// address, the input subscription), then hands every event to esp_hidd unchanged.
void gattsEvent(esp_gatts_cb_event_t event, esp_gatt_if_t gattsIf, esp_ble_gatts_cb_param_t* param) {
  EspBleHidDriver::Impl* s = g_impl;
  if (s != nullptr) {
    if (event == ESP_GATTS_REG_EVT && param->reg.status == ESP_GATT_OK && param->reg.app_id == ESP_GATT_UUID_HID_SVC) {
      s->hidGattsIf = gattsIf;
    } else if (event == ESP_GATTS_CONNECT_EVT) {
      // Per-connection state starts here, synchronously, not in the async esp_hidd handler (which
      // can run after a following connection has already authenticated). Every GATT interface
      // reports the connect; only the first one resets.
      const bool hadBond = esp_ble_get_bond_device_num() > 0;
      std::lock_guard<std::mutex> lock(s->mu);
      if (!s->hasConnection) {
        std::memcpy(s->connAddress, param->connect.remote_bda, sizeof(s->connAddress));
        s->hasConnection = true;
        s->authOk = false;
        s->subscriptions.clear();
        s->securedPosted = false;
        s->hadBondAtConnect = hadBond;
        s->generation.fetch_add(1);
      }
    } else if (event == ESP_GATTS_DISCONNECT_EVT) {
      bool orphan = false;
      {
        std::lock_guard<std::mutex> lock(s->mu);
        if (s->hasConnection) {
          // The stack stored the bond at authentication; the controller only hears of the link
          // at the first subscribe. Dropped in between, that bond belongs to nobody.
          orphan = s->authOk && !s->securedPosted && !s->hadBondAtConnect;
          s->hasConnection = false;
          s->authOk = false;
          s->subscriptions.clear();
          s->securedPosted = false;
          s->generation.fetch_add(1);  // jobs queued for this link are stale
        }
      }
      if (orphan) {
        removeAllBonds();
      }
    }
  }
  esp_hidd_gatts_event_handler(event, gattsIf, param);
  if (s != nullptr && event == ESP_GATTS_WRITE_EVT && gattsIf == s->hidGattsIf && !param->write.is_prep) {
    // A 2-byte write on the HID service is a CCCD write: its descriptors are the only ones that
    // size there (the battery CCCD is on another interface). Notifications or indications both
    // count, as in esp_hidd; the write itself needs an encrypted link.
    const CccChange change = decodeCccWrite(param->write.value, param->write.len);
    bool subscribed;
    {
      std::lock_guard<std::mutex> lock(s->mu);
      s->subscriptions.apply(param->write.handle, change);
      subscribed = s->subscriptions.any();
    }
    if (change == CccChange::Enabled && subscribed) {
      s->maybePostSecured();  // a disable never posts anything, before or after Secured
    }
  }
}

void hiddEvent(void*, esp_event_base_t, std::int32_t id, void*) {
  EspBleHidDriver::Impl* s = g_impl;
  if (s == nullptr) {
    return;
  }
  switch (static_cast<esp_hidd_event_t>(id)) {
    case ESP_HIDD_START_EVENT:
      s->readySeen.store(true);
      s->post(DriverEvent::Kind::Ready);
      break;
    case ESP_HIDD_CONNECT_EVENT:
      s->connected.store(true);
      s->post(DriverEvent::Kind::Connected);  // identity is unknown until encryption
      break;
    case ESP_HIDD_DISCONNECT_EVENT:
      s->connected.store(false);
      s->pairingAllowed.store(false);
      s->post(DriverEvent::Kind::Disconnected);
      break;
    default:
      break;  // output, feature, protocol mode and control: nothing the watch acts on
  }
}

void senderTask(void*) {
  EspBleHidDriver::Impl* s = g_impl;
  for (;;) {
    SendJob job;
    if (xQueueReceive(s->sendQueue, &job, portMAX_DELAY) != pdTRUE) {
      continue;
    }
    if (job.generation != s->generation.load()) {
      continue;  // queued for a link that is gone; the owner already dropped it, never resend
    }
    // esp_hidd blocks until the stack has taken the report, so it runs here and never on the
    // owner task. A refusal means the host has not subscribed or the link is gone: not sent. If
    // the stack never returns, this task stays blocked: the owner times the report out, and later
    // reports are refused. Lab item: confirm it cannot happen with notifications.
    bool ok = s->connected.load() && s->dev != nullptr;
    if (ok) {
      ok = esp_hidd_dev_input_set(s->dev, 0, kKeyboardReportId, job.report, sizeof(job.report)) == ESP_OK;
    }
    RawEvent result;
    result.kind = DriverEvent::Kind::ReportResult;
    result.token = job.token;
    result.ok = ok;
    s->post(result);
  }
}

}  // namespace

void EspBleHidDriver::Impl::startAdvertisingNow() {
  esp_ble_adv_data_t data = advData(mode.load());
  if (esp_ble_gap_config_adv_data(&data) != ESP_OK) {
    wantAdvertising.store(false);
    post(DriverEvent::Kind::AdvertisingEnded);
  }
}

EspBleHidDriver::EspBleHidDriver() : impl_(std::make_unique<Impl>()) {
  impl_->events = xQueueCreate(kEventQueueDepth, sizeof(RawEvent));
  impl_->sendQueue = xQueueCreate(1, sizeof(SendJob));
  g_impl = impl_.get();
}

EspBleHidDriver::~EspBleHidDriver() { g_impl = nullptr; }

void EspBleHidDriver::initialize() {
  Impl& s = *impl_;
  s.initStarted = true;
  s.initStartUs = esp_timer_get_time();
  if (s.events == nullptr || s.sendQueue == nullptr) {
    s.postInitFailed();
    return;
  }

  // Bluedroid keeps its bonds in the default `nvs` partition. Never erased here: a bond store
  // we cannot read is a fault to report, not something to wipe for convenience.
  if (nvs_flash_init() != ESP_OK) {
    ESP_LOGE(kTag, "%s: stack storage unavailable", fault::kHidStack);
    s.postInitFailed();
    return;
  }

  esp_bt_controller_config_t cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
  const esp_err_t released = esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);
  if ((released != ESP_OK && released != ESP_ERR_INVALID_STATE) || esp_bt_controller_init(&cfg) != ESP_OK ||
      esp_bt_controller_enable(ESP_BT_MODE_BLE) != ESP_OK || esp_bluedroid_init() != ESP_OK ||
      esp_bluedroid_enable() != ESP_OK) {
    ESP_LOGE(kTag, "%s: controller or host start failed", fault::kHidStack);
    s.postInitFailed();
    return;
  }

  // Name suffix: the last two bytes of the device address, as printed on nothing else we log.
  const std::uint8_t* address = esp_bt_dev_get_address();
  std::snprintf(s.name, sizeof(s.name), "Padel Remote-%02X%02X", address != nullptr ? address[4] : 0,
                address != nullptr ? address[5] : 0);

  // LE Secure Connections with bonding. IO capability none: Just Works, so the first pairing has
  // no man-in-the-middle protection (ARCHITECTURE 6.2). The explicit timed window is the control.
  esp_ble_auth_req_t auth = ESP_LE_AUTH_REQ_SC_BOND;
  esp_ble_io_cap_t io = ESP_IO_CAP_NONE;
  std::uint8_t keys = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
  std::uint8_t keySize = 16;
  bool ok = esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE, &auth, sizeof(auth)) == ESP_OK &&
            esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &io, sizeof(io)) == ESP_OK &&
            esp_ble_gap_set_security_param(ESP_BLE_SM_SET_INIT_KEY, &keys, sizeof(keys)) == ESP_OK &&
            esp_ble_gap_set_security_param(ESP_BLE_SM_SET_RSP_KEY, &keys, sizeof(keys)) == ESP_OK &&
            esp_ble_gap_set_security_param(ESP_BLE_SM_MAX_KEY_SIZE, &keySize, sizeof(keySize)) == ESP_OK &&
            esp_ble_gap_set_device_name(s.name) == ESP_OK &&
            esp_ble_gap_register_callback(gapEvent) == ESP_OK &&
            esp_ble_gatts_register_callback(gattsEvent) == ESP_OK;

  static esp_hid_raw_report_map_t reportMaps[] = {
      {kKeyboardReportMap, static_cast<std::uint16_t>(sizeof(kKeyboardReportMap))}};
  static esp_hid_device_config_t config = {};
  config.vendor_id = 0x16C0;
  config.product_id = 0x05DF;
  config.version = 0x0100;
  config.device_name = s.name;
  config.manufacturer_name = "Padel Buddy";
  config.serial_number = "0000";
  config.report_maps = reportMaps;
  config.report_maps_len = 1;
  ok = ok && esp_hidd_dev_init(&config, ESP_HID_TRANSPORT_BLE, hiddEvent, &s.dev) == ESP_OK &&
       xTaskCreate(senderTask, "padel_hid_tx", 4096, nullptr, tskIDLE_PRIORITY + 3, nullptr) == pdPASS;
  if (!ok) {
    ESP_LOGE(kTag, "%s: HID service start failed", fault::kHidStack);
    s.postInitFailed();
  }
  // Ready comes from esp_hidd's start event, via poll().
}

void EspBleHidDriver::startAdvertising(AdvertisingMode mode) {
  Impl& s = *impl_;
  s.mode.store(mode);
  s.pairingAllowed.store(mode == AdvertisingMode::Open);
  s.wantAdvertising.store(true);
  s.startAdvertisingNow();
}

void EspBleHidDriver::stopAdvertising() {
  Impl& s = *impl_;
  s.wantAdvertising.store(false);
  s.pairingAllowed.store(false);
  esp_ble_gap_stop_advertising();
}

void EspBleHidDriver::disconnect() {
  Impl& s = *impl_;
  s.pairingAllowed.store(false);
  std::uint8_t address[6];
  {
    std::lock_guard<std::mutex> lock(s.mu);
    if (!s.hasConnection) {
      return;
    }
    std::memcpy(address, s.connAddress, sizeof(address));
  }
  esp_ble_gap_disconnect(address);
}

void EspBleHidDriver::deleteBond(const ports::PeerId& peer) {
  esp_ble_bond_dev_t list[kMaxBonds];
  BondAddresses bonds[kMaxBonds];
  const int n = readBonds(list);
  for (int i = 0; i < n; ++i) {
    bonds[i] = addressesOf(list[i]);
  }
  if (const auto index = findBondByPeer(bonds, static_cast<std::size_t>(n), peer)) {
    esp_ble_remove_bond_device(list[*index].bd_addr);  // this bond only, by the stack's own address
  }
}

std::optional<ports::PeerId> EspBleHidDriver::bondedPeer() const {
  esp_ble_bond_dev_t list[kMaxBonds];
  if (readBonds(list) <= 0) {
    return std::nullopt;
  }
  char id[kPeerChars];
  peerChars(addressesOf(list[0]), id);
  return ports::PeerId(id);
}

void EspBleHidDriver::sendReport(std::uint32_t token, const hid_v2::Report& report) {
  SendJob job;
  job.token = token;
  job.generation = impl_->generation.load();
  std::memcpy(job.report, report.data(), sizeof(job.report));
  if (impl_->sendQueue == nullptr || xQueueSend(impl_->sendQueue, &job, 0) != pdTRUE) {
    RawEvent refused;
    refused.kind = DriverEvent::Kind::ReportResult;
    refused.token = token;
    refused.ok = false;
    impl_->post(refused);
  }
}

void EspBleHidDriver::poll(const Sink& sink) {
  Impl& s = *impl_;
  if (!sink || s.events == nullptr) {
    return;
  }
  RawEvent raw;
  while (xQueueReceive(s.events, &raw, 0) == pdTRUE) {
    DriverEvent event;
    event.kind = raw.kind;
    event.peer = raw.peer;
    event.newBond = raw.newBond;
    event.supported = raw.supported;
    event.token = raw.token;
    event.ok = raw.ok;
    event.code = raw.code;
    sink(event);
  }
  if (s.lostLink.exchange(false)) {
    DriverEvent lost;
    lost.kind = DriverEvent::Kind::Disconnected;
    sink(lost);
  }
  if (s.initStarted && !s.readySeen.load() && !s.initFailureSeen.load() &&
      esp_timer_get_time() - s.initStartUs > kInitTimeoutUs) {
    s.initFailureSeen.store(true);
    DriverEvent failed;
    failed.kind = DriverEvent::Kind::InitFailed;
    failed.code = fault::kHidStack;
    sink(failed);
  }
}

}  // namespace padel::firmware
