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

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <xf86drmMode.h>

#include <cstddef>
#include <memory>
#include <vector>

#include "compositor/CompositionPlanner.h"
#include "compositor/CompositorTestUtils.h"
#include "compositor/GenericCompositionPlanner.h"
#include "compositor/LayerData.h"
#include "drm/CommitStatus.h"
#include "drm/DrmDevice.h"
#include "drm/DrmPlane.h"
#include "drm/DrmTestUtils.h"
#include "hwc/HwcLayer.h"

namespace android::drm_hwcomposer {
namespace {

using ::testing::_;
using ::testing::Ref;
using ::testing::Return;

class MockGenericPlannerDisplay : public MockCompositorDisplay {
 public:
  MOCK_METHOD(bool, HasValidPlaneForLayer, (const HwcLayer&),
              (const, override));
};

void SetupCommonExpectations(MockGenericPlannerDisplay& display,
                             size_t num_planes) {
  EXPECT_CALL(display, GetFlatCon()).WillRepeatedly(Return(nullptr));
  EXPECT_CALL(display, CtmByGpu()).WillRepeatedly(Return(false));
  EXPECT_CALL(display, UseColorPipeline()).WillRepeatedly(Return(false));
  EXPECT_CALL(display, ForcedScalingWithGpu()).WillRepeatedly(Return(false));
  EXPECT_CALL(display, GetNumAvailablePlanes())
      .WillRepeatedly(Return(num_planes));
  EXPECT_CALL(display, GetCursorPlane()).WillRepeatedly(Return(nullptr));
}

TEST(GenericCompositionPlannerTest,
     UnsupportedBottomLayerOnlyForcesThatLayerToClient) {
  GenericCompositionPlanner planner;
  MockGenericPlannerDisplay mock_display;
  SetupCommonExpectations(mock_display, /*num_planes=*/6);

  HwcLayer
      wallpaper = CompositorTestUtils::CreateLayer(&mock_display,
                                                   IRect{.left = 0,
                                                         .top = 0,
                                                         .right = 1600,
                                                         .bottom = 2560},
                                                   /*z_order=*/1,
                                                   CompositionType::kDevice);
  HwcLayer
      launcher = CompositorTestUtils::CreateLayer(&mock_display,
                                                  IRect{.left = 0,
                                                        .top = 0,
                                                        .right = 1600,
                                                        .bottom = 2560},
                                                  /*z_order=*/3,
                                                  CompositionType::kDevice);
  HwcLayer
      status_bar = CompositorTestUtils::CreateLayer(&mock_display,
                                                    IRect{.left = 1540,
                                                          .top = 0,
                                                          .right = 1600,
                                                          .bottom = 2560},
                                                    /*z_order=*/7,
                                                    CompositionType::kDevice);
  HwcLayer taskbar = CompositorTestUtils::CreateLayer(&mock_display,
                                                      IRect{.left = 0,
                                                            .top = 0,
                                                            .right = 360,
                                                            .bottom = 2560},
                                                      /*z_order=*/8,
                                                      CompositionType::kDevice);

  EXPECT_CALL(mock_display, GetOrderLayersByZPos())
      .WillOnce(Return(std::vector<const HwcLayer*>{&wallpaper, &launcher,
                                                    &status_bar, &taskbar}));

  EXPECT_CALL(mock_display, HasValidPlaneForLayer(Ref(wallpaper)))
      .WillOnce(Return(false));
  EXPECT_CALL(mock_display, HasValidPlaneForLayer(Ref(launcher)))
      .WillOnce(Return(true));
  EXPECT_CALL(mock_display, HasValidPlaneForLayer(Ref(status_bar)))
      .WillOnce(Return(true));
  EXPECT_CALL(mock_display, HasValidPlaneForLayer(Ref(taskbar)))
      .WillOnce(Return(true));

  EXPECT_CALL(mock_display, TestComposition(_))
      .WillOnce(Return(CommitStatus::Success()));

  auto [composition, short_circuited] = planner.ValidateDisplay(&mock_display);

  EXPECT_FALSE(short_circuited);
  EXPECT_EQ(composition.flatten_reason,
            CompositionPlanner::FlattenReason::kNone);
  EXPECT_EQ(composition.composition_types,
            (CompositionPlanner::CompositionTypeMap{
                {&wallpaper, CompositionType::kClient},
                {&launcher, CompositionType::kDevice},
                {&status_bar, CompositionType::kDevice},
                {&taskbar, CompositionType::kDevice},
            }));
}

TEST(GenericCompositionPlannerTest,
     SingleUnsupportedLayerSkipsTestComposition) {
  GenericCompositionPlanner planner;
  MockGenericPlannerDisplay mock_display;
  SetupCommonExpectations(mock_display, /*num_planes=*/6);

  HwcLayer video = CompositorTestUtils::CreateLayer(&mock_display,
                                                    IRect{.left = 0,
                                                          .top = 0,
                                                          .right = 1600,
                                                          .bottom = 2560},
                                                    /*z_order=*/1,
                                                    CompositionType::kDevice);

  EXPECT_CALL(mock_display, GetOrderLayersByZPos())
      .WillOnce(Return(std::vector<const HwcLayer*>{&video}));
  EXPECT_CALL(mock_display, HasValidPlaneForLayer(Ref(video)))
      .WillOnce(Return(false));
  EXPECT_CALL(mock_display, TestComposition(_)).Times(0);

  auto [composition, short_circuited] = planner.ValidateDisplay(&mock_display);

  EXPECT_FALSE(short_circuited);
  EXPECT_EQ(composition.flatten_reason,
            CompositionPlanner::FlattenReason::kNone);
  EXPECT_EQ(composition.composition_types,
            (CompositionPlanner::CompositionTypeMap{
                {&video, CompositionType::kClient},
            }));
}

TEST(GenericCompositionPlannerTest,
     NonContiguousUnsupportedLayersFormBoundingClientRange) {
  GenericCompositionPlanner planner;
  MockGenericPlannerDisplay mock_display;
  SetupCommonExpectations(mock_display, /*num_planes=*/6);

  HwcLayer l0 = CompositorTestUtils::CreateLayer(&mock_display,
                                                 IRect{.left = 0,
                                                       .top = 0,
                                                       .right = 1600,
                                                       .bottom = 2560},
                                                 /*z_order=*/1,
                                                 CompositionType::kDevice);
  HwcLayer l1 = CompositorTestUtils::CreateLayer(&mock_display,
                                                 IRect{.left = 0,
                                                       .top = 0,
                                                       .right = 1600,
                                                       .bottom = 2560},
                                                 /*z_order=*/3,
                                                 CompositionType::kDevice);
  HwcLayer l2 = CompositorTestUtils::CreateLayer(&mock_display,
                                                 IRect{.left = 1540,
                                                       .top = 0,
                                                       .right = 1600,
                                                       .bottom = 2560},
                                                 /*z_order=*/7,
                                                 CompositionType::kDevice);
  HwcLayer l3 = CompositorTestUtils::CreateLayer(&mock_display,
                                                 IRect{.left = 0,
                                                       .top = 0,
                                                       .right = 360,
                                                       .bottom = 2560},
                                                 /*z_order=*/8,
                                                 CompositionType::kDevice);

  EXPECT_CALL(mock_display, GetOrderLayersByZPos())
      .WillOnce(Return(std::vector<const HwcLayer*>{&l0, &l1, &l2, &l3}));

  EXPECT_CALL(mock_display, HasValidPlaneForLayer(Ref(l0)))
      .WillOnce(Return(false));
  EXPECT_CALL(mock_display, HasValidPlaneForLayer(Ref(l1)))
      .WillOnce(Return(true));
  EXPECT_CALL(mock_display, HasValidPlaneForLayer(Ref(l2)))
      .WillOnce(Return(false));
  EXPECT_CALL(mock_display, HasValidPlaneForLayer(Ref(l3)))
      .WillOnce(Return(true));

  EXPECT_CALL(mock_display, TestComposition(_))
      .WillOnce(Return(CommitStatus::Success()));

  auto [composition, short_circuited] = planner.ValidateDisplay(&mock_display);

  EXPECT_FALSE(short_circuited);
  EXPECT_EQ(composition.flatten_reason,
            CompositionPlanner::FlattenReason::kNone);
  EXPECT_EQ(composition.composition_types,
            (CompositionPlanner::CompositionTypeMap{
                {&l0, CompositionType::kClient},
                {&l1, CompositionType::kClient},
                {&l2, CompositionType::kClient},
                {&l3, CompositionType::kDevice},
            }));
}

TEST(GenericCompositionPlannerTest,
     CursorOnCursorPlaneDoesNotQueryNonCursorPlanes) {
  GenericCompositionPlanner planner;
  MockGenericPlannerDisplay mock_display;
  EXPECT_CALL(mock_display, GetFlatCon()).WillRepeatedly(Return(nullptr));
  EXPECT_CALL(mock_display, CtmByGpu()).WillRepeatedly(Return(false));
  EXPECT_CALL(mock_display, UseColorPipeline()).WillRepeatedly(Return(false));
  EXPECT_CALL(mock_display, ForcedScalingWithGpu())
      .WillRepeatedly(Return(false));
  EXPECT_CALL(mock_display, GetNumAvailablePlanes()).WillRepeatedly(Return(6));

  FakeDrmDevice device;
  auto cursor_plane = std::make_shared<FakeDrmPlane>(device,
                                                     DRM_PLANE_TYPE_CURSOR,
                                                     /*is_valid=*/true);
  EXPECT_CALL(mock_display, GetCursorPlane())
      .WillRepeatedly(Return(cursor_plane->BindPipeline(nullptr)));
  EXPECT_CALL(mock_display, CursorPlaneNeedsColorPipeline(_))
      .WillOnce(Return(false));

  HwcLayer app = CompositorTestUtils::CreateLayer(&mock_display,
                                                  IRect{.left = 0,
                                                        .top = 0,
                                                        .right = 1600,
                                                        .bottom = 2560},
                                                  /*z_order=*/1,
                                                  CompositionType::kDevice);
  HwcLayer cursor = CompositorTestUtils::CreateLayer(&mock_display,
                                                     IRect{.left = 0,
                                                           .top = 0,
                                                           .right = 64,
                                                           .bottom = 64},
                                                     /*z_order=*/9,
                                                     CompositionType::kCursor);

  EXPECT_CALL(mock_display, GetOrderLayersByZPos())
      .WillOnce(Return(std::vector<const HwcLayer*>{&app, &cursor}));
  EXPECT_CALL(mock_display, HasValidPlaneForLayer(Ref(app)))
      .WillOnce(Return(true));
  EXPECT_CALL(mock_display, HasValidPlaneForLayer(Ref(cursor))).Times(0);
  EXPECT_CALL(mock_display, TestComposition(_))
      .WillRepeatedly(Return(CommitStatus::Success()));

  auto [composition, short_circuited] = planner.ValidateDisplay(&mock_display);

  EXPECT_FALSE(short_circuited);
  EXPECT_EQ(composition.composition_types,
            (CompositionPlanner::CompositionTypeMap{
                {&app, CompositionType::kDevice},
                {&cursor, CompositionType::kCursor},
            }));
  EXPECT_TRUE(composition.cursor_plane_validated.value_or(false));
}

}  // namespace
}  // namespace android::drm_hwcomposer

// NOLINTEND(readability-magic-numbers)
