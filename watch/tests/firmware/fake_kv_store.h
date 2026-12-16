#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "adapters/kv_store.h"

namespace padel::testing {

// In-memory KvStore with a durable and a pending layer: a set is visible at once but only a
// successful commit survives restart(). Faults are switches; every write is logged.
class FakeKvStore : public firmware::KvStore {
 public:
  struct Write {
    std::string ns;
    std::string key;
    std::vector<std::uint8_t> value;
  };

  firmware::KvOpenStatus open() override {
    ++opens;
    return openStatus;
  }
  std::optional<std::vector<std::uint8_t>> getBlob(const char* ns, const char* key) const override {
    ++reads;
    if (failGet) {
      return std::nullopt;
    }
    const auto k = std::make_pair(std::string(ns), std::string(key));
    if (const auto p = pending_.find(k); p != pending_.end()) {
      return p->second;
    }
    if (const auto d = durable_.find(k); d != durable_.end()) {
      return d->second;
    }
    return std::nullopt;
  }
  bool setBlob(const char* ns, const char* key, const std::vector<std::uint8_t>& value) override {
    if (failSet) {
      return false;
    }
    writes.push_back({ns, key, value});
    pending_[{ns, key}] = value;
    return true;
  }
  bool commit() override {
    ++commits;
    if (failCommit) {
      return false;
    }
    for (auto& [k, v] : pending_) {
      durable_[k] = v;
    }
    pending_.clear();
    return true;
  }

  // Seed a durable blob, valid or garbage.
  void seed(const char* ns, const char* key, std::vector<std::uint8_t> value) {
    durable_[{ns, key}] = std::move(value);
  }
  // A power cycle: uncommitted data is gone.
  void restart() { pending_.clear(); }

  firmware::KvOpenStatus openStatus = firmware::KvOpenStatus::Ready;
  bool failGet = false;
  bool failSet = false;
  bool failCommit = false;
  int opens = 0;
  int commits = 0;
  mutable int reads = 0;
  std::vector<Write> writes;

 private:
  std::map<std::pair<std::string, std::string>, std::vector<std::uint8_t>> durable_;
  std::map<std::pair<std::string, std::string>, std::vector<std::uint8_t>> pending_;
};

}  // namespace padel::testing
