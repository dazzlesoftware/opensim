// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace opensim::script {
// Trusted parsed-source authority, separate from effective runtime vtable slots.
// Abstract slots have no delegate target and no executable native helper.
struct YEngineOrdinaryAbstractVirtualDeclaration {
    std::size_t slot = 0;
    std::string source_method, delegate_signature;
};

// Owner keys are original YObjectCode class indices, not native parser indices.
using YEngineAbstractVirtualDeclarations =
    std::map<std::int32_t, std::vector<YEngineOrdinaryAbstractVirtualDeclaration>>;
} // namespace opensim::script
