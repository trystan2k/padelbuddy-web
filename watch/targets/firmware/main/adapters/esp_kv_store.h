#pragma once

#include <memory>

#include "adapters/kv_store.h"

namespace padel::firmware {

// KvStore over one named NVS partition. The only code that calls the NVS API.
std::unique_ptr<KvStore> makeEspKvStore(const char* partitionLabel);

}  // namespace padel::firmware
