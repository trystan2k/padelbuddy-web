#include "adapters/esp_kv_store.h"

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

namespace padel::firmware {

namespace {

constexpr const char* kTag = "padel-kv";

class EspKvStore : public KvStore {
 public:
  explicit EspKvStore(const char* label) : label_(label) {}
  ~EspKvStore() override { closePending(); }

  // Initializes the settings partition only. A full or newer-format partition is erased
  // once and re-initialized (Recovered). The default `nvs` partition and the rest of the
  // flash are never touched.
  KvOpenStatus open() override {
    esp_err_t err = nvs_flash_init_partition(label_);
    KvOpenStatus status = KvOpenStatus::Ready;
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
      if (nvs_flash_erase_partition(label_) != ESP_OK) {
        ESP_LOGE(kTag, "partition %s erase failed", label_);
        return KvOpenStatus::Failed;
      }
      err = nvs_flash_init_partition(label_);
      status = KvOpenStatus::Recovered;
    }
    if (err != ESP_OK) {
      ESP_LOGE(kTag, "partition %s init failed: %s", label_, esp_err_to_name(err));
      return KvOpenStatus::Failed;
    }
    ready_ = true;
    return status;
  }

  std::optional<std::vector<std::uint8_t>> getBlob(const char* ns, const char* key) const override {
    if (!ready_) {
      return std::nullopt;
    }
    nvs_handle_t handle = 0;
    if (nvs_open_from_partition(label_, ns, NVS_READONLY, &handle) != ESP_OK) {
      return std::nullopt;
    }
    std::size_t size = 0;
    std::optional<std::vector<std::uint8_t>> out;
    if (nvs_get_blob(handle, key, nullptr, &size) == ESP_OK) {
      std::vector<std::uint8_t> bytes(size);
      if (nvs_get_blob(handle, key, bytes.data(), &size) == ESP_OK && size == bytes.size()) {
        out = std::move(bytes);
      }
    }
    nvs_close(handle);
    return out;
  }

  bool setBlob(const char* ns, const char* key, const std::vector<std::uint8_t>& value) override {
    if (!ready_) {
      return false;
    }
    closePending();
    if (nvs_open_from_partition(label_, ns, NVS_READWRITE, &pending_) != ESP_OK) {
      pending_ = 0;
      return false;
    }
    if (nvs_set_blob(pending_, key, value.data(), value.size()) != ESP_OK) {
      closePending();
      return false;
    }
    return true;
  }

  bool commit() override {
    if (pending_ == 0) {
      return false;
    }
    const bool ok = nvs_commit(pending_) == ESP_OK;
    closePending();
    return ok;
  }

 private:
  void closePending() {
    if (pending_ != 0) {
      nvs_close(pending_);
      pending_ = 0;
    }
  }

  const char* label_;
  bool ready_ = false;
  nvs_handle_t pending_ = 0;
};

}  // namespace

std::unique_ptr<KvStore> makeEspKvStore(const char* partitionLabel) {
  return std::make_unique<EspKvStore>(partitionLabel);
}

}  // namespace padel::firmware
