/*
 * Copyright (C) 2026 The Android Open Source Project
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

// NOLINTBEGIN(readability-magic-numbers)

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "bufferinfo/BufferInfo.h"
#include "compositor/LayerData.h"
#include "compositor/LayerToPlaneJoiningPlan.h"

namespace android::drm_hwcomposer {
namespace {

LayerData MakeLayer(uint32_t width) {
  LayerData layer;
  layer.bi = BufferInfo{};
  layer.bi->width = width;
  return layer;
}

TEST(LayerToPlaneJoiningPlanTest, UpdatesClientLayerByPlanIndex) {
  LayerToPlaneJoiningPlan plan;
  plan.plan.emplace_back(MakeLayer(10), nullptr, 0);
  plan.plan.emplace_back(MakeLayer(20), nullptr, 1);
  plan.plan.emplace_back(MakeLayer(30), nullptr, 2);
  plan.client_z_order = 1;

  ASSERT_TRUE(plan.UpdateClientLayer(MakeLayer(99)));

  EXPECT_EQ(plan.plan[0].layer.bi->width, 10U);
  EXPECT_EQ(plan.plan[1].layer.bi->width, 99U);
  EXPECT_EQ(plan.plan[2].layer.bi->width, 30U);
}

TEST(LayerToPlaneJoiningPlanTest, UpdatesClientLayerAtIndexZero) {
  LayerToPlaneJoiningPlan plan;
  plan.plan.emplace_back(MakeLayer(10), nullptr, 0);
  plan.client_z_order = 0;

  ASSERT_TRUE(plan.UpdateClientLayer(MakeLayer(99)));

  EXPECT_EQ(plan.plan[0].layer.bi->width, 99U);
}

TEST(LayerToPlaneJoiningPlanTest, RejectsInvalidClientIndex) {
  LayerToPlaneJoiningPlan plan;
  plan.plan.emplace_back(MakeLayer(10), nullptr, 0);

  plan.client_z_order = -1;
  EXPECT_FALSE(plan.UpdateClientLayer(MakeLayer(99)));
  EXPECT_EQ(plan.plan[0].layer.bi->width, 10U);

  plan.client_z_order = 1;
  EXPECT_FALSE(plan.UpdateClientLayer(MakeLayer(99)));
  EXPECT_EQ(plan.plan[0].layer.bi->width, 10U);
}

TEST(LayerToPlaneJoiningPlanTest, NoClientLayerIsNoOp) {
  LayerToPlaneJoiningPlan plan;
  plan.plan.emplace_back(MakeLayer(10), nullptr, 0);

  EXPECT_TRUE(plan.UpdateClientLayer(MakeLayer(99)));
  EXPECT_EQ(plan.plan[0].layer.bi->width, 10U);
}

TEST(LayerToPlaneJoiningPlanTest, FindsClientPlanIndex) {
  int first = 0;
  int second = 0;
  int third = 0;
  int missing = 0;
  const std::vector<const int *> layers{&first, &second, &third};

  const auto second_index = FindClientPlanIndex(layers, &second);
  ASSERT_TRUE(second_index.has_value());
  EXPECT_EQ(*second_index, 1);

  const auto first_index = FindClientPlanIndex(layers, &first);
  ASSERT_TRUE(first_index.has_value());
  EXPECT_EQ(*first_index, 0);

  EXPECT_FALSE(FindClientPlanIndex(layers, &missing).has_value());
  EXPECT_FALSE(FindClientPlanIndex(layers, static_cast<const int *>(nullptr))
                   .has_value());
}

}  // namespace
}  // namespace android::drm_hwcomposer

// NOLINTEND(readability-magic-numbers)
