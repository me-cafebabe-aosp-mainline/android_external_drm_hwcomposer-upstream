/*
 * Copyright (C) 2022 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "LayerData.h"

namespace android::drm_hwcomposer {

class DrmPlane;
struct DrmDisplayPipeline;
template <typename T>
class BindingOwner;

template <typename T>
std::optional<int> FindClientPlanIndex(const std::vector<const T *> &layers,
                                       const T *client_layer) {
  for (size_t i = 0; i < layers.size(); ++i) {
    if (layers[i] == client_layer) {
      return static_cast<int>(i);
    }
  }
  return std::nullopt;
}

struct LayerToPlaneJoiningPlan {
  struct LayerToPlaneJoining {
    LayerData layer;
    std::shared_ptr<BindingOwner<DrmPlane>> plane;
    int z_pos;

    // TODO: Before we allow C++20, we need this custom constructor to eliminate
    // unnecessary memory copying (LayerData is big) with vector::emplace_back.
    LayerToPlaneJoining(LayerData &&layer,
                        std::shared_ptr<BindingOwner<DrmPlane>> plane,
                        int z_pos)
        : layer(std::move(layer)), plane(std::move(plane)), z_pos(z_pos) {
    }
  };

  std::vector<LayerToPlaneJoining> plan;
  // 0-based index into |plan| for the client target layer (not SF z-order).
  std::optional<int> client_z_order;

  // Updates the CLIENT layer entry, returning false for an invalid index.
  // A plan without a CLIENT layer is unchanged and returns true.
  bool UpdateClientLayer(const LayerData &client_layer) {
    if (!client_z_order) {
      return true;
    }
    const int client_idx = *client_z_order;
    if (client_idx < 0 || static_cast<size_t>(client_idx) >= plan.size()) {
      return false;
    }
    plan[client_idx].layer = client_layer;
    return true;
  }

  static auto CreateLayerToPlaneJoiningPlan(
      const DrmDisplayPipeline &pipe, std::vector<LayerData> composition,
      std::optional<LayerData> cursor_layer = std::nullopt)
      -> std::unique_ptr<LayerToPlaneJoiningPlan>;
};

}  // namespace android::drm_hwcomposer
