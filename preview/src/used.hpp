// Every native the preview uses, and nothing else.
#pragma once
#include <cstdint>

namespace ace::preview::used {
constexpr std::uint64_t
    kCreate = 0x15B993B9A8320786, kCamExists = 0x89B028FBEAC52BA8, kCoord = 0x611B6219061182BE, kRot = 0xF52878E69C20597E, kFov = 0x77262BD6D89991A6,
    kNear = 0x8D59EC9B56DBFD7D, kFar = 0x09CFDEEEA1CD7E84, kActive = 0x9EC7FF3778D6A435, kShowScript = 0x1B6BD1B0CCD7EE98, kRendering = 0x3AC92C60BBEA0759, kDestroy = 0x2802AEBAB1981F49,
    kGameCam = 0xB7CB1BED799F158E, kCinematic = 0xCE552407408387F8, kFirstPerson = 0x6BA55EF6A2A154F5, kKeepIdleAway = 0xB1C4929E3F0CECF8,
    kCutscene = 0x5729033625EDA6F2, kSwitching = 0xAD6886E212DF34E0, kMission = 0x5649534553544F02, kThread = 0x9410969FAAADA3CB,
    kPed = 0x6471F11FF69D8A77, kCoords = 0x6C660BB25792A0F9, kDead = 0x7736AFC7CCE82124, kInVehicle = 0xE2DA35F466854298, kOffset = 0x4F1ED7B7E7660CD7,
    kBoneIndex = 0x41A551CEC0BD72F7, kBonePlace = 0xCB97E35A7D305AF1, kSpeed = 0x5ACC207E04945AEF, kGettingIn = 0xA8DDB87144F9D4D4,
    kSwimming = 0xED6A4B3D621CD89C, kUnderWater = 0xAC66D0CB3FDB7965, kFalling = 0x0E3B205C046D5EFD, kFallen = 0xA7E3A4AAB81B1688, kJumping = 0xFF5F4068312543A6,
    kClimbing = 0xB74019DCAC1734B0, kLadder = 0x4972AD4AA69BCBDB, kInAir = 0xB68DFF497791C813, kParachute = 0xF0E3EDFF82317425, kFighting = 0x9959D871B7A60E03, kVisible = 0x805BFB3500369134,
    kRay = 0x5CE1AA79C886F927, kRayAnswer = 0xAEF704E212175383, kLamp = 0xF206D80B2D261FB3,
    kIsPerson = 0xD225B15A307E896E; // IS_ENTITY_A_PED, for what a ray has hit
constexpr std::uint32_t kCameraTypes[2] = {0x019286A9, 0xFFE1773D}; // DEFAULT_SCRIPTED_CAMERA, DEFAULT_SCRIPTED_FLY_CAMERA
constexpr std::int32_t kBones[4] = {21030, 56200, 45454, 33646};    // head, pelvis, left foot, right foot
constexpr std::int32_t kHands[2] = {34606, 22798};                  // left, right
}
