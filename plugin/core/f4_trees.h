// f4_trees.h: written by v2/tools/gen_trees.py from the builders in Fallout 4 1.10.163. Don't edit by hand.
#pragma once
#include "f4_tree.h"

namespace f4
{
enum ContextId { context_EquipContext, context_Gun, context_RangedMovement, context_Cover, context_FindAttackLocation, context_AvoidThreat, context_CloseMovement, context_FlankingMovement, context_ChargingMovement, context_Hide, context_Flee, context_Search, context_Grenade, context_Throw, context_Block, context_Melee, context_MovementRequest, context_AcquireObject };
enum LeafId { leaf_EquipObject, leaf_EquipRangedWeapon, leaf_EquipSpell, leaf_Pause, leaf_GunFire, leaf_GunSuppressiveFire, leaf_GunBurstFire, leaf_GunSuppressiveBurstFire, leaf_GunFireCharge, leaf_GunSuppressiveFireCharge, leaf_GunReloadBehindCover, leaf_GunReload, leaf_Composite_MovementIdle_TrackTarget, leaf_MaintainOptimalRange, leaf_AcquireOptimalRange, leaf_Strafe, leaf_AdjustRange, leaf_Composite_Crouch_CheckRangedTarget, leaf_Composite_MovementIdle_CheckRangedTarget, leaf_FindCover, leaf_WaitBehindCover, leaf_AttackFromCover, leaf_BlindFireFromCover, leaf_ChangeCoverDirection, leaf_CoverPairedRush, leaf_CoverFlank, leaf_CoverAdvance, leaf_CoverRush, leaf_ChangeCoverStance, leaf_ChangeCoverPosition, leaf_FindLateralAttackLocation, leaf_FindAttackLocation, leaf_FindHoldPositionAttackLocation, leaf_FindAllyAttackLocation, leaf_SetBlackboardData, leaf_EvadeThreat, leaf_DodgeThreat, leaf_AvoidThreatCover, leaf_AvoidThreat, leaf_FallbackToRanged, leaf_Advance, leaf_Surround, leaf_CircleDistant, leaf_MovementIdle, leaf_Reposition, leaf_Fallback, leaf_Circle, leaf_Backoff, leaf_Stalk, leaf_Distract, leaf_Flank, leaf_Chase, leaf_FlankDistant, leaf_WatchTarget, leaf_Animate, leaf_SetBlackboardFlag, leaf_FlipDynamicObject, leaf_AOEAttack, leaf_Withdraw, leaf_ChargePast, leaf_SprintAway, leaf_Sideswipe, leaf_EnableBlackboardFlag, leaf_FleeToCover, leaf_MoveToReference, leaf_Flee, leaf_TrackTarget, leaf_FaceAngle, leaf_Hide, leaf_Panic, leaf_FleeToAlly, leaf_FleeThroughDoor, leaf_SearchTakeCover, leaf_SearchLocation, leaf_Search, leaf_SearchWander, leaf_SearchCenter, leaf_SearchInvestigateFromCover, leaf_SearchInvestigateDoor, leaf_GrenadeThrow, leaf_GrenadeFlushTarget, leaf_GrenadeThrowAtGroup, leaf_Throw, leaf_BlockAttack, leaf_Bash, leaf_Block, leaf_BlockThreat, leaf_Parry, leaf_SpecialAttack, leaf_Attack, leaf_RetargetAttack, leaf_MovementRequest, leaf_CheckUnreachableTarget, leaf_FindValidLocation, leaf_FindValidLocationLargeActor, leaf_FindValidLocationOnNavmesh, leaf_ReturnToCombatArea, leaf_FindObject, leaf_FollowPath, leaf_AcquireItem, leaf_AcquireFurniture, leaf_UseTurret, leaf_AttackLow, leaf_PursueTarget };
enum LockId { lock_CombatActionResource, lock_CombatMovementResource };
enum EventId { event_CombatNewThreatEvent, event_WaitForMovementRequest, event_CombatUnreachableTargetAddedEvent_const };
enum TreeRoot { tree_Action = 0, tree_ActionEquipmentSelector = 6, tree_Gun = 41, tree_Movement = 64, tree_RangedMovement = 85, tree_UseCover = 109, tree_MoveInCover = 125, tree_FindAttackLocation = 145, tree_AvoidThreat = 153, tree_CloseMovement = 174, tree_FlankingMovement = 197, tree_ChargingMovement = 210, tree_ChargingCloseMovement = 249, tree_Hide = 272, tree_Flee = 287, tree_Search = 309, tree_Grenade = 339, tree_Throw = 350, tree_Block = 357, tree_Melee = 380, tree_MovementRequest = 393, tree_CheckUnreachableTarget = 401, tree_FindValidLocation = 407, tree_ReturnToCombatArea = 412, tree_AcquireObject = 414, tree_Combat = 436, tree_LowCombat = 440 };

const Node kTrees[] = {
    {kRoot, 0, -1, 1, -1, -1, -1, -1, 0, 0.0f, "Root - Action"},  // 0
    {kRepeat, 3, 0, 2, -1, -1, -1, -1, -1, 0.001f, "Action Repeat"},  // 1
    {kAcquire, 0, 1, 3, -1, -1, -1, -1, 0, 2.0f, "Acquire Action Resource"},  // 2
    {kSpawnParallel, 1, 2, 4, -1, -1, 0, -1, -1, 0.0f, "Use Equipment Parallel"},  // 3
    {kContext, 0, 3, 5, -1, -1, -1, -1, 0, 0.0f, "Equipment Slot Context"},  // 4
    {kLink, 0, 4, -1, -1, -1, -1, -1, 6, 0.0f, "Equipment Slot Action Link"},  // 5
    {kRoot, 0, -1, 7, -1, -1, -1, -1, 1, 0.0f, "Root - ActionEquipmentSelector"},  // 6
    {kRepeat, 3, 6, 8, -1, -1, -1, -1, -1, 0.001f, "Action Equipment Selector Repeat"},  // 7
    {kDynamicIf, 0, 7, 9, -1, 1, -1, -1, -1, 0.0f, "!Action Equipment Dynamic Conditional Node"},  // 8
    {kRepeat, 3, 8, 10, -1, -1, -1, -1, -1, 0.001f, "Action Equipment Selector Repeat"},  // 9
    {kIf, 0, 9, 11, -1, -1, 2, -1, -1, 0.0f, "ConditionalNode - Check Equip"},  // 10
    {kSequence, 0, 10, 12, -1, -1, -1, -1, -1, 0.0f, "Check Equip"},  // 11
    {kSelectValue, 0, 11, 13, -1, 3, -1, -1, -1, 0.0f, "Action Equipment Selector"},  // 12
    {kSequence, 0, 12, 14, 16, 4, -1, -1, -1, 0.0f, "Melee Sequence"},  // 13
    {kLeaf, 0, 13, -1, 15, -1, -1, -1, 0, 0.0f, "Equip Weapon"},  // 14
    {kLink, 0, 13, -1, -1, -1, -1, -1, 380, 0.0f, "Melee Link"},  // 15
    {kSequence, 0, 12, 17, 23, 5, -1, -1, -1, 0.0f, "Ranged Sequence"},  // 16
    {kLeaf, 0, 16, -1, 18, -1, -1, -1, 1, 0.0f, "Equip Ranged Weapon"},  // 17
    {kSelectValue, 0, 16, 19, -1, 6, -1, -1, -1, 0.0f, "Ranged Weapon Selector"},  // 18
    {kLink, 0, 18, -1, 20, 5, -1, -1, 41, 0.0f, "Gun Link"},  // 19
    {kLink, 0, 18, -1, 21, 7, -1, -1, 339, 0.0f, "Grenade Link"},  // 20
    {kLink, 0, 18, -1, 22, 8, -1, -1, 350, 0.0f, "Thrown Link"},  // 21
    {kLink, 0, 18, -1, -1, 4, -1, -1, -1, 0.0f, "Bow Link"},  // 22
    {kSequence, 0, 12, 24, 26, 7, -1, -1, -1, 0.0f, "Shield Sequence"},  // 23
    {kLeaf, 0, 23, -1, 25, -1, -1, -1, 0, 0.0f, "Equip Shield"},  // 24
    {kLink, 0, 23, -1, -1, -1, -1, -1, 357, 0.0f, "Block Link"},  // 25
    {kSequence, 0, 12, 27, 29, 8, -1, -1, -1, 0.0f, "Magic Sequence"},  // 26
    {kLeaf, 0, 26, -1, 28, -1, -1, -1, 2, 0.0f, "Equip Magic"},  // 27
    {kLink, 0, 26, -1, -1, -1, -1, -1, -1, 0.0f, "Magic Link"},  // 28
    {kSequence, 0, 12, 30, 32, 9, -1, -1, -1, 0.0f, "Potion Sequence"},  // 29
    {kEval, 0, 29, -1, 31, -1, 10, -1, -1, 0.0f, "Equip Potion"},  // 30
    {kLink, 0, 29, -1, -1, -1, -1, -1, -1, 0.0f, "Potion Link"},  // 31
    {kSequence, 0, 12, 33, 35, 11, -1, -1, -1, 0.0f, "Staff Sequence"},  // 32
    {kLeaf, 0, 32, -1, 34, -1, -1, -1, 0, 0.0f, "Equip Staff"},  // 33
    {kLink, 0, 32, -1, -1, -1, -1, -1, -1, 0.0f, "Staff Link"},  // 34
    {kSequence, 0, 12, 36, 38, 12, -1, -1, -1, 0.0f, "Scroll Sequence"},  // 35
    {kLeaf, 0, 35, -1, 37, -1, -1, -1, 0, 0.0f, "Equip Scroll"},  // 36
    {kLink, 0, 35, -1, -1, -1, -1, -1, -1, 0.0f, "Scroll Link"},  // 37
    {kSequence, 0, 12, 39, -1, 13, -1, -1, -1, 0.0f, "Empty Sequence"},  // 38
    {kEval, 0, 38, -1, 40, -1, 10, -1, -1, 0.0f, "Equip Empty"},  // 39
    {kLeaf, 0, 38, -1, -1, -1, -1, -1, 3, 0.0f, "Equip Pause"},  // 40
    {kRoot, 0, -1, 42, -1, -1, -1, -1, 2, 0.0f, "Root - Gun"},  // 41
    {kContext, 0, 41, 43, -1, -1, -1, -1, 1, 0.0f, "Gun Context"},  // 42
    {kRepeat, 3, 42, 44, -1, -1, -1, -1, -1, 0.001f, "Gun Attack Repeat"},  // 43
    {kFallback, 0, 43, 45, -1, -1, -1, -1, -1, 0.0f, "Gun Attack Selector"},  // 44
    {kSelectIndex, 0, 44, 46, 58, 14, -1, -1, -1, 0.0f, "Gun Attack Type Selector"},  // 45
    {kIf, 1, 45, 47, 50, -1, 15, -1, -1, 0.0f, "RandomNode - Fire Selector"},  // 46
    {kLoopFallback, 0, 46, 48, -1, -1, -1, -1, -1, 0.0f, "Fire Selector"},  // 47
    {kLeaf, 0, 47, -1, 49, -1, -1, -1, 4, 0.0f, "Fire"},  // 48
    {kLeaf, 0, 47, -1, -1, -1, -1, -1, 5, 0.0f, "Suppressive Fire"},  // 49
    {kIf, 1, 45, 51, 54, -1, 15, -1, -1, 0.0f, "RandomNode - Burst Fire Selector"},  // 50
    {kLoopFallback, 0, 50, 52, -1, -1, -1, -1, -1, 0.0f, "Burst Fire Selector"},  // 51
    {kLeaf, 0, 51, -1, 53, -1, -1, -1, 6, 0.0f, "Burst Fire"},  // 52
    {kLeaf, 0, 51, -1, -1, -1, -1, -1, 7, 0.0f, "Suppressive Burst Fire"},  // 53
    {kIf, 1, 45, 55, -1, -1, 15, -1, -1, 0.0f, "RandomNode - Fire Charge Selector"},  // 54
    {kFallback, 0, 54, 56, -1, -1, -1, -1, -1, 0.0f, "Fire Charge Selector"},  // 55
    {kLeaf, 0, 55, -1, 57, -1, -1, -1, 8, 0.0f, "Fire Charge"},  // 56
    {kLeaf, 0, 55, -1, -1, -1, -1, -1, 9, 0.0f, "Suppressive Fire Charge"},  // 57
    {kIf, 1, 44, 59, 63, -1, 16, -1, -1, 0.0f, "ConditionalNode - Reload Selector"},  // 58
    {kFallback, 0, 58, 60, -1, -1, -1, -1, -1, 0.0f, "Reload Selector"},  // 59
    {kIf, 1, 59, 61, 62, -1, 17, -1, -1, 0.0f, "RandomNode - Reload Behind Cover"},  // 60
    {kLeaf, 0, 60, -1, -1, -1, -1, -1, 10, 0.0f, "Reload Behind Cover"},  // 61
    {kLeaf, 0, 59, -1, -1, -1, -1, -1, 11, 0.0f, "Reload"},  // 62
    {kIdle, 0, 44, -1, -1, -1, -1, -1, -1, 0.25f, "Gun Attack Idle"},  // 63
    {kRoot, 0, -1, 65, -1, -1, -1, -1, 3, 0.0f, "Root - Movement"},  // 64
    {kSequence, 0, 64, 66, -1, -1, -1, -1, -1, 0.0f, "Movement Sequence"},  // 65
    {kIdle, 0, 65, -1, 67, -1, -1, -1, -1, 0.25f, "Initial Movement Delay"},  // 66
    {kWaitFor, 0, 65, -1, 68, 18, -1, -1, -1, 0.0f, "Wait for Equip"},  // 67
    {kParallel, 0, 65, 69, -1, -1, -1, -1, -1, 0.0f, "Movement Parallel"},  // 68
    {kLink, 0, 68, -1, 70, -1, -1, -1, 401, 0.0f, "Check Unreachable Target Link"},  // 69
    {kLink, 0, 68, -1, 71, -1, -1, -1, 393, 0.0f, "Movement Request Link"},  // 70
    {kLink, 0, 68, -1, 72, -1, -1, -1, 414, 0.0f, "Acquire Object Link"},  // 71
    {kAcquire, 0, 68, 73, 84, -1, -1, -1, 1, 2.0f, "Acquire Movement Resource"},  // 72
    {kRepeat, 3, 72, 74, -1, -1, -1, -1, -1, 0.001f, "Movement Repeat"},  // 73
    {kDynamicSelect, 0, 73, 75, -1, -1, -1, -1, -1, 0.25f, "!Movement Selector"},  // 74
    {kLeaf, 0, 74, -1, 76, 19, 20, -1, 12, 0.0f, "Cannot Move "},  // 75
    {kLink, 0, 74, -1, 77, 21, -1, -1, -1, 0.0f, "Flight Link"},  // 76
    {kLink, 0, 74, -1, 78, 22, -1, -1, 407, 0.0f, "Find Valid Location Link"},  // 77
    {kLink, 0, 74, -1, 79, 23, -1, -1, 412, 0.0f, "Return to Combat Area Link"},  // 78
    {kLink, 0, 74, -1, 80, 24, -1, -1, 287, 0.0f, "Flee Link"},  // 79
    {kLink, 0, 74, -1, 81, 25, -1, -1, 272, 0.0f, "Hide Link"},  // 80
    {kLink, 0, 74, -1, 82, 26, -1, -1, 309, 0.0f, "Search Link"},  // 81
    {kLink, 0, 74, -1, 83, 27, -1, -1, 85, 0.0f, "Ranged Movement Link"},  // 82
    {kLink, 0, 74, -1, -1, 4, -1, -1, 174, 0.0f, "Close Movement Link"},  // 83
    {kLink, 0, 68, -1, -1, -1, -1, -1, 153, 0.0f, "Avoid Threat Link"},  // 84
    {kRoot, 0, -1, 86, -1, -1, -1, -1, 4, 0.0f, "Root - RangedMovement"},  // 85
    {kContext, 0, 85, 87, -1, -1, -1, -1, 2, 0.0f, "Ranged Movement Context"},  // 86
    {kSequence, 0, 86, 88, -1, -1, -1, -1, -1, 0.0f, "Ranged Movement Sequence"},  // 87
    {kWaitFor, 0, 87, -1, 89, 28, -1, -1, -1, 0.0f, "Wait To Draw Weapon"},  // 88
    {kIdle, 0, 87, -1, 90, -1, -1, -1, -1, 0.01f, "Initial Ranged Movement Delay"},  // 89
    {kRepeat, 3, 87, 91, -1, -1, -1, -1, -1, 0.001f, "Ranged Movement Repeat"},  // 90
    {kFallback, 0, 90, 92, -1, -1, -1, -1, -1, 0.0f, "Ranged Movement Selector"},  // 91
    {kLink, 0, 91, -1, 93, -1, -1, -1, 109, 0.0f, "Use Cover"},  // 92
    {kLink, 0, 91, -1, 94, -1, -1, -1, 145, 0.0f, "Find Attack Location"},  // 93
    {kSequence, 0, 91, 95, -1, -1, -1, -1, -1, 0.0f, "Ranged Movement Sequence"},  // 94
    {kFallback, 0, 94, 96, 104, -1, -1, -1, -1, 0.0f, "Ranged Movement Primary Selector"},  // 95
    {kIf, 1, 95, 97, 100, -1, 29, -1, -1, 0.0f, "ConditionalNode - Maintain Optimal Range Selector"},  // 96
    {kFallback, 0, 96, 98, -1, -1, -1, -1, -1, 0.0f, "Maintain Optimal Range Selector"},  // 97
    {kLeaf, 0, 97, -1, 99, -1, -1, -1, 13, 0.0f, "Maintain Optimal Range"},  // 98
    {kLeaf, 0, 97, -1, -1, -1, -1, -1, 14, 0.0f, "Acquire Optimal Range"},  // 99
    {kSelectRandomChance, 0, 95, 101, 103, -1, -1, -1, -1, 0.0f, "Ranged Movement Secondary Selector"},  // 100
    {kLeaf, 0, 100, -1, 102, 30, -1, -1, 15, 0.0f, "Strafe"},  // 101
    {kLeaf, 0, 100, -1, -1, 31, -1, -1, 16, 0.0f, "Adjust Range"},  // 102
    {kForceSuccess, 0, 95, -1, -1, -1, -1, -1, -1, 0.0f, "Force Success"},  // 103
    {kChangePriority, 0, 94, 105, -1, -1, -1, -1, 1, 1.0f, "Change Movement Resource Priority"},  // 104
    {kFallback, 0, 104, 106, -1, -1, -1, -1, -1, 0.0f, "Ranged Movement Idle Selector"},  // 105
    {kIf, 1, 105, 107, 108, -1, 32, -1, -1, 0.0f, "RandomNode - Crouch"},  // 106
    {kLeaf, 0, 106, -1, -1, -1, -1, -1, 17, 0.0f, "Crouch"},  // 107
    {kLeaf, 0, 105, -1, -1, -1, 33, -1, 18, 0.0f, "Wait"},  // 108
    {kRoot, 0, -1, 110, -1, -1, -1, -1, 5, 0.0f, "Root - UseCover"},  // 109
    {kContext, 0, 109, 111, -1, -1, -1, -1, 3, 0.0f, "Cover Context"},  // 110
    {kSequence, 0, 110, 112, -1, -1, -1, -1, -1, 0.0f, "Find Cover Sequence"},  // 111
    {kIf, 0, 111, 113, 114, -1, 34, -1, -1, 0.0f, "ConditionalNode - Find Cover"},  // 112
    {kLeaf, 0, 112, -1, -1, -1, -1, -1, 19, 0.0f, "Find Cover"},  // 113
    {kLoop, 0, 111, 115, -1, -1, -1, -1, -1, 0.0f, "Use Cover Loop"},  // 114
    {kLeaf, 0, 114, -1, 116, -1, -1, -1, 20, 0.0f, "Wait Behind Cover"},  // 115
    {kLink, 0, 114, -1, 117, -1, -1, -1, 125, 0.0f, "Move In Cover After Wait Link"},  // 116
    {kIf, 0, 114, 118, 119, -1, 35, -1, -1, 0.0f, "ConditionalNode - Wait Before Attack"},  // 117
    {kLeaf, 0, 117, -1, -1, -1, 36, -1, 20, 0.0f, "Wait Before Attack"},  // 118
    {kSelectRandomChoice, 0, 114, 120, 122, 37, -1, -1, -1, 0.0f, "Cover Attack Selector"},  // 119
    {kLeaf, 0, 119, -1, 121, -1, -1, -1, 21, 0.0f, "Attack From Cover"},  // 120
    {kLeaf, 0, 119, -1, -1, -1, -1, -1, 22, 0.0f, "Blindfire From Cover"},  // 121
    {kLink, 0, 114, -1, 123, -1, -1, -1, 125, 0.0f, "Move In Cover After Attack Link"},  // 122
    {kIf, 0, 114, 124, -1, -1, 38, -1, -1, 0.0f, "ConditionalNode - Check Should Fail"},  // 123
    {kForceFail, 0, 123, -1, -1, -1, -1, -1, -1, 0.0f, "Check Should Fail"},  // 124
    {kRoot, 0, -1, 126, -1, -1, -1, -1, 6, 0.0f, "Root - MoveInCover"},  // 125
    {kSequence, 0, 125, 127, -1, -1, -1, -1, -1, 0.0f, "Move In Cover Sequence"},  // 126
    {kEval, 0, 126, -1, 128, -1, 39, -1, -1, 0.0f, "Update Cover Location Data"},  // 127
    {kSelectIndex, 0, 126, 129, -1, 40, -1, -1, -1, 0.0f, "Check Should Move In Cover"},  // 128
    {kIgnoreFailure, 0, 128, 130, 131, -1, -1, -1, -1, 0.0f, "Ignore Change Direction Failure"},  // 129
    {kLeaf, 0, 129, -1, -1, -1, -1, -1, 23, 0.0f, "Change Direction"},  // 130
    {kFallback, 0, 128, 132, -1, -1, -1, -1, -1, 0.0f, "Move In Cover Selector"},  // 131
    {kFallbackRandom, 0, 131, 133, 142, -1, -1, -1, -1, 0.0f, "Move In Cover Chance Selector"},  // 132
    {kLeaf, 0, 132, -1, 134, 41, -1, -1, 24, 0.0f, "Paired Rush"},  // 133
    {kLeaf, 0, 132, -1, 135, 42, -1, -1, 25, 0.0f, "Flank Cover"},  // 134
    {kFallback, 0, 132, 136, 139, 43, -1, -1, -1, 0.0f, "Advance/Rush Selector"},  // 135
    {kLeaf, 0, 135, -1, 137, -1, -1, -1, 26, 0.0f, "Advance Cover"},  // 136
    {kIf, 1, 135, 138, -1, -1, 44, -1, -1, 0.0f, "ConditionalNode - Rush From Cover"},  // 137
    {kLeaf, 0, 137, -1, -1, -1, -1, -1, 27, 0.0f, "Rush From Cover"},  // 138
    {kLeaf, 0, 132, -1, 140, 45, -1, -1, 28, 0.0f, "Change Cover Stance"},  // 139
    {kLeaf, 0, 132, -1, 141, 46, -1, -1, 29, 0.0f, "Change Cover Position"},  // 140
    {kLeaf, 0, 132, -1, -1, 47, 48, -1, 19, 0.0f, "Change Cover"},  // 141
    {kLeaf, 0, 131, -1, 143, -1, -1, -1, 23, 0.0f, "Change Direction"},  // 142
    {kIf, 1, 131, 144, -1, -1, 44, -1, -1, 0.0f, "ConditionalNode - Force Success"},  // 143
    {kForceSuccess, 0, 143, -1, -1, -1, -1, -1, -1, 0.0f, "Force Success"},  // 144
    {kRoot, 0, -1, 146, -1, -1, -1, -1, 7, 0.0f, "Root - FindAttackLocation"},  // 145
    {kContext, 0, 145, 147, -1, -1, -1, -1, 4, 0.0f, "Find Attack Location Context"},  // 146
    {kFallback, 0, 146, 148, -1, -1, -1, -1, -1, 0.0f, "Find Attack Location Selector"},  // 147
    {kLeaf, 0, 147, -1, 149, -1, -1, -1, 30, 0.0f, "Find Lateral Attack Location"},  // 148
    {kLeaf, 0, 147, -1, 150, -1, -1, -1, 31, 0.0f, "Find Attack Location"},  // 149
    {kLeaf, 0, 147, -1, 151, -1, -1, -1, 32, 0.0f, "Find Hold Position Location"},  // 150
    {kLeaf, 0, 147, -1, 152, -1, -1, -1, 33, 0.0f, "Find Ally Attack Location"},  // 151
    {kLeaf, 0, 147, -1, -1, -1, 49, 50, 34, 0.0f, "Set Failed Timestamp"},  // 152
    {kRoot, 0, -1, 154, -1, -1, -1, -1, 8, 0.0f, "Root - AvoidThreat"},  // 153
    {kWaitEvent, 0, 153, 155, -1, -1, -1, -1, 0, 0.0f, "Wait For Threat"},  // 154
    {kContext, 0, 154, 156, -1, -1, -1, -1, 5, 0.0f, "Avoid Threat Context"},  // 155
    {kImmediateFallback, 0, 155, 157, -1, -1, -1, -1, -1, 0.0f, "Avoid Threat Selector"},  // 156
    {kEval, 0, 156, -1, 158, -1, 51, -1, -1, 0.0f, "Process Threats"},  // 157
    {kIf, 1, 156, 159, 161, -1, 52, -1, -1, 0.0f, "ConditionalNode - Check Should Evade"},  // 158
    {kAcquire, 1, 158, 160, -1, -1, -1, -1, 1, 5.0f, "Check Should Evade"},  // 159
    {kLeaf, 0, 159, -1, -1, -1, -1, -1, 35, 0.0f, "Evade Threat"},  // 160
    {kIf, 1, 156, 162, 166, -1, 53, -1, -1, 0.0f, "ConditionalNode - Check Should Dodge"},  // 161
    {kAcquire, 1, 161, 163, -1, -1, -1, -1, 1, 5.0f, "Check Should Dodge"},  // 162
    {kSelectIndex, 0, 162, 164, -1, 54, -1, -1, -1, 0.0f, "Dodge Selector"},  // 163
    {kLeaf, 0, 163, -1, 165, -1, -1, -1, 36, 0.0f, "Dodge Threat"},  // 164
    {kLeaf, 0, 163, -1, -1, -1, -1, -1, 37, 0.0f, "Dodge Threat Using Cover"},  // 165
    {kIf, 1, 156, 167, -1, -1, 55, -1, -1, 0.0f, "ConditionalNode - Check Should Avoid"},  // 166
    {kAcquire, 1, 166, 168, -1, -1, -1, -1, 1, 5.0f, "Check Should Avoid"},  // 167
    {kFallback, 0, 167, 169, -1, -1, -1, -1, -1, 0.0f, "Avoid Threat Selector"},  // 168
    {kIf, 1, 168, 170, 171, -1, 54, -1, -1, 0.0f, "ConditionalNode - Avoid Threat Using Cover"},  // 169
    {kLeaf, 0, 169, -1, -1, -1, -1, -1, 37, 0.0f, "Avoid Threat Using Cover"},  // 170
    {kSequence, 0, 168, 172, -1, -1, -1, -1, -1, 0.0f, "Avoid Threat Sequence"},  // 171
    {kLeaf, 0, 171, -1, 173, -1, -1, -1, 38, 0.0f, "Avoid Threat"},  // 172
    {kResetResource, 0, 171, -1, -1, -1, -1, -1, 1, 0.0f, "Reset Movement Resource"},  // 173
    {kRoot, 0, -1, 175, -1, -1, -1, -1, 9, 0.0f, "Root - CloseMovement"},  // 174
    {kContext, 0, 174, 176, -1, -1, -1, -1, 6, 0.0f, "Close Movement Context"},  // 175
    {kRepeat, 3, 175, 177, -1, -1, -1, -1, -1, 0.001f, "Movement Repeat"},  // 176
    {kSelectFirstTrue, 0, 176, 178, -1, -1, -1, -1, -1, 0.0f, "Movement Selector"},  // 177
    {kFallback, 0, 177, 179, 186, 56, -1, -1, -1, 0.0f, "Out of Range Movement Selector"},  // 178
    {kIf, 1, 178, 180, 181, -1, 57, -1, -1, 0.0f, "ConditionalNode - Fallback To Ranged"},  // 179
    {kLeaf, 0, 179, -1, -1, -1, -1, -1, 39, 0.0f, "Fallback To Ranged"},  // 180
    {kLeaf, 0, 178, -1, 182, -1, -1, -1, 40, 0.0f, "Advance"},  // 181
    {kLeaf, 0, 178, -1, 183, -1, -1, -1, 41, 0.0f, "Surround"},  // 182
    {kIf, 1, 178, 184, 185, -1, 58, -1, -1, 0.0f, "RandomNode - Circle Distant"},  // 183
    {kLeaf, 0, 183, -1, -1, -1, -1, -1, 42, 0.0f, "Circle Distant"},  // 184
    {kLeaf, 0, 178, -1, -1, -1, 59, -1, 43, 0.0f, "Close Movement Idle"},  // 185
    {kFallback, 0, 177, 187, 190, 60, -1, -1, -1, 0.0f, "Out of Position Movement Selector"},  // 186
    {kLeaf, 0, 186, -1, 188, -1, -1, -1, 44, 0.0f, "Reposition"},  // 187
    {kLeaf, 0, 186, -1, 189, -1, -1, -1, 41, 0.0f, "Surround"},  // 188
    {kLeaf, 0, 186, -1, -1, -1, 59, -1, 43, 0.0f, "Close Movement Idle"},  // 189
    {kFallback, 0, 177, 191, -1, 4, -1, -1, -1, 0.0f, "In Range Movement Selector"},  // 190
    {kSelectRandomChance, 0, 190, 192, 194, -1, -1, -1, -1, 0.0f, "Fallback/Circle Selector"},  // 191
    {kLeaf, 0, 191, -1, 193, 61, -1, -1, 45, 0.0f, "Fallback"},  // 192
    {kLeaf, 0, 191, -1, -1, 62, -1, -1, 46, 0.0f, "Circle"},  // 193
    {kIf, 1, 190, 195, 196, -1, 63, -1, -1, 0.0f, "RandomNode - Backoff"},  // 194
    {kLeaf, 0, 194, -1, -1, -1, -1, -1, 47, 0.0f, "Backoff"},  // 195
    {kLeaf, 0, 190, -1, -1, -1, 59, -1, 43, 0.0f, "Close Movement Idle"},  // 196
    {kRoot, 0, -1, 198, -1, -1, -1, -1, 10, 0.0f, "Root - FlankingMovement"},  // 197
    {kContext, 0, 197, 199, -1, -1, -1, -1, 7, 0.0f, "Flanking Movement Context"},  // 198
    {kRepeat, 3, 198, 200, -1, -1, -1, -1, -1, 0.001f, "Flank Repeat"},  // 199
    {kSequence, 0, 199, 201, -1, -1, -1, -1, -1, 0.0f, "Flank Sequence"},  // 200
    {kIf, 0, 200, 202, 203, -1, 64, -1, -1, 0.0f, "ConditionalNode - Stalk"},  // 201
    {kLeaf, 0, 201, -1, -1, -1, -1, -1, 48, 0.0f, "Stalk"},  // 202
    {kIf, 0, 200, 204, 205, -1, 65, -1, -1, 0.0f, "ConditionalNode - Distract"},  // 203
    {kLeaf, 0, 203, -1, -1, -1, -1, -1, 49, 0.0f, "Distract"},  // 204
    {kFallback, 0, 200, 206, -1, -1, -1, -1, -1, 0.0f, "Flank Selector"},  // 205
    {kLeaf, 0, 205, -1, 207, -1, -1, -1, 50, 0.0f, "Flank"},  // 206
    {kLeaf, 0, 205, -1, 208, -1, -1, -1, 51, 0.0f, "Chase"},  // 207
    {kLeaf, 0, 205, -1, 209, -1, -1, -1, 52, 0.0f, "Flank Distant"},  // 208
    {kLeaf, 0, 205, -1, -1, -1, 4, -1, 53, 0.0f, "Watch Target"},  // 209
    {kRoot, 0, -1, 211, -1, -1, -1, -1, 11, 0.0f, "Root - ChargingMovement"},  // 210
    {kContext, 0, 210, 212, -1, -1, -1, -1, 8, 0.0f, "Charging Movement Context"},  // 211
    {kRepeat, 3, 211, 213, -1, -1, -1, -1, -1, 0.001f, "Charging Movement Repeat"},  // 212
    {kFallback, 0, 212, 214, -1, -1, -1, -1, -1, 0.0f, "Action Selector"},  // 213
    {kIf, 1, 213, 215, 218, -1, 66, -1, -1, 0.0f, "RandomNode - Initial Stomp-Roar"},  // 214
    {kSequence, 0, 214, 216, -1, -1, -1, -1, -1, 0.0f, "Initial Stomp-Roar"},  // 215
    {kLeaf, 0, 215, -1, 217, -1, 67, 4, 54, 0.0f, "Stomp-Roar"},  // 216
    {kLeaf, 0, 215, -1, -1, -1, 68, 69, 55, 0.0f, "Set Stomp Roar Flag"},  // 217
    {kIf, 1, 213, 219, 222, -1, 70, -1, -1, 0.0f, "RandomNode - Charging Close Movement (Too Long Without Hitting Target)"},  // 218
    {kSequence, 0, 218, 220, -1, -1, -1, -1, -1, 0.0f, "Charging Close Movement (Too Long Without Hitting Target)"},  // 219
    {kDo, 0, 219, -1, 221, -1, 71, -1, -1, 0.0f, "Reset Timer"},  // 220
    {kLink, 0, 219, -1, -1, -1, -1, -1, 249, 0.0f, "ChargingCloseMovement"},  // 221
    {kIf, 1, 213, 223, 224, -1, 72, -1, -1, 0.0f, "RandomNode - Flip-Throw Nearby Dynamic Object"},  // 222
    {kLeaf, 0, 222, -1, -1, -1, -1, -1, 56, 0.0f, "Flip-Throw Nearby Dynamic Object"},  // 223
    {kIf, 1, 213, 225, 226, -1, 73, -1, -1, 0.0f, "RandomNode - Flip-Throw Dynamic Object"},  // 224
    {kLeaf, 0, 224, -1, -1, -1, -1, -1, 56, 0.0f, "Flip-Throw Dynamic Object"},  // 225
    {kIf, 1, 213, 227, 228, -1, 74, -1, -1, 0.0f, "RandomNode - CombatBehaviorAOEAttack"},  // 226
    {kLeaf, 0, 226, -1, -1, -1, -1, -1, 57, 0.0f, "CombatBehaviorAOEAttack"},  // 227
    {kIf, 1, 213, 229, 238, -1, 75, -1, -1, 0.0f, "RandomNode - Charge Past Sequence"},  // 228
    {kSequence, 0, 228, 230, -1, -1, -1, -1, -1, 0.0f, "Charge Past Sequence"},  // 229
    {kLeaf, 0, 229, -1, 231, -1, -1, -1, 58, 0.0f, "Withdraw (Before Charge)"},  // 230
    {kIf, 0, 229, 232, 235, -1, 76, -1, -1, 0.0f, "RandomNode - Potential Roar (Before Charge)"},  // 231
    {kSequence, 0, 231, 233, -1, -1, -1, -1, -1, 0.0f, "Potential Roar (Before Charge)"},  // 232
    {kDo, 0, 232, -1, 234, -1, 77, -1, -1, 0.0f, "Reset Roar Timer"},  // 233
    {kLeaf, 0, 232, -1, -1, -1, 67, 4, 54, 0.0f, "Roar (Before Charge)"},  // 234
    {kLeaf, 0, 229, -1, 236, -1, -1, -1, 59, 0.0f, "Charge"},  // 235
    {kLeaf, 0, 229, -1, 237, -1, -1, -1, 60, 0.0f, "Sprint Away (After Charge)"},  // 236
    {kLeaf, 0, 229, -1, -1, -1, 9, 78, 58, 0.0f, "Withdraw (After Charge)"},  // 237
    {kIf, 1, 213, 239, 244, -1, 79, -1, -1, 0.0f, "RandomNode - Sideswipe Sequence"},  // 238
    {kSequence, 0, 238, 240, -1, -1, -1, -1, -1, 0.0f, "Sideswipe Sequence"},  // 239
    {kLeaf, 0, 239, -1, 241, -1, -1, -1, 58, 0.0f, "Withdraw (Before Sideswipe)"},  // 240
    {kLeaf, 0, 239, -1, 242, -1, -1, -1, 61, 0.0f, "Sideswipe"},  // 241
    {kLeaf, 0, 239, -1, 243, -1, -1, -1, 60, 0.0f, "Sprint Away (After Sideswipe)"},  // 242
    {kLeaf, 0, 239, -1, -1, -1, 9, 78, 58, 0.0f, "Withdraw (After Sideswipe)"},  // 243
    {kIf, 1, 213, 245, 248, -1, 80, -1, -1, 0.0f, "RandomNode - Relent Sequence"},  // 244
    {kSequence, 0, 244, 246, -1, -1, -1, -1, -1, 0.0f, "Relent Sequence"},  // 245
    {kLeaf, 0, 245, -1, 247, -1, 78, 78, 58, 0.0f, "Relent"},  // 246
    {kLeaf, 0, 245, -1, -1, -1, 67, 13, 54, 0.0f, "Roar (After Relent)"},  // 247
    {kLink, 0, 213, -1, -1, 4, -1, -1, 249, 0.0f, "Charging Close Movement Link"},  // 248
    {kRoot, 0, -1, 250, -1, -1, -1, -1, 12, 0.0f, "Root - ChargingCloseMovement"},  // 249
    {kFallback, 0, 249, 251, -1, -1, -1, -1, -1, 0.0f, "Action Selector"},  // 250
    {kDynamicSelect, 0, 250, 252, -1, -1, -1, -1, -1, 1.0f, "Charging Movement Dynamic Selector"},  // 251
    {kForceFail, 0, 251, -1, 253, 81, -1, -1, -1, 0.0f, "Abort Dynamic Movement to Flip-Throw Nearby Dynamic Object"},  // 252
    {kSequence, 0, 251, 254, 256, 82, -1, -1, -1, 0.0f, "Disengage From Standard Close Actions; Return to Charging Actions"},  // 253
    {kDo, 0, 253, -1, 255, -1, 83, -1, -1, 0.0f, "Reset Timer"},  // 254
    {kForceFail, 0, 253, -1, -1, -1, -1, -1, -1, 0.0f, "Return to charging actions"},  // 255
    {kFallback, 0, 251, 257, 261, 56, -1, -1, -1, 0.0f, "Out of Range Movement Selector"},  // 256
    {kLeaf, 0, 256, -1, 258, -1, 69, -1, 59, 0.0f, "Sprint Back Into Range"},  // 257
    {kLeaf, 0, 256, -1, 259, -1, -1, -1, 40, 0.0f, "Advance"},  // 258
    {kLeaf, 0, 256, -1, 260, -1, -1, -1, 41, 0.0f, "Surround"},  // 259
    {kIdle, 0, 256, -1, -1, -1, -1, -1, -1, 0.25f, "Charging Movement Idle"},  // 260
    {kFallback, 0, 251, 262, 265, 60, -1, -1, -1, 0.0f, "Out of Position Movement Selector"},  // 261
    {kLeaf, 0, 261, -1, 263, -1, -1, -1, 44, 0.0f, "Reposition"},  // 262
    {kLeaf, 0, 261, -1, 264, -1, -1, -1, 41, 0.0f, "Surround"},  // 263
    {kIdle, 0, 261, -1, -1, -1, -1, -1, -1, 0.25f, "Charging Movement Idle"},  // 264
    {kFallback, 0, 251, 266, -1, 4, -1, -1, -1, 0.0f, "In Range Movement Selector"},  // 265
    {kSelectRandomChance, 0, 265, 267, 269, -1, -1, -1, -1, 0.0f, "Fallback/Circle Selector"},  // 266
    {kLeaf, 0, 266, -1, 268, 61, -1, -1, 45, 0.0f, "Fallback"},  // 267
    {kLeaf, 0, 266, -1, -1, 62, -1, -1, 46, 0.0f, "Circle"},  // 268
    {kIf, 1, 265, 270, 271, -1, 63, -1, -1, 0.0f, "RandomNode - Backoff"},  // 269
    {kLeaf, 0, 269, -1, -1, -1, -1, -1, 47, 0.0f, "Backoff"},  // 270
    {kIdle, 0, 265, -1, -1, -1, -1, -1, -1, 0.25f, "Charging Movement Idle"},  // 271
    {kRoot, 0, -1, 273, -1, -1, -1, -1, 13, 0.0f, "Root - Hide"},  // 272
    {kContext, 0, 272, 274, -1, -1, -1, -1, 9, 0.0f, "Hide Context"},  // 273
    {kLeaf, 0, 273, 275, -1, -1, 84, -1, 62, 0.0f, "Enable Hiding Flag"},  // 274
    {kRepeat, 3, 274, 276, -1, -1, -1, -1, -1, 0.001f, "Hide Repeat"},  // 275
    {kSequence, 0, 275, 277, -1, -1, -1, -1, -1, 0.0f, "Hide Sequence"},  // 276
    {kFallback, 0, 276, 278, 283, -1, -1, -1, -1, 0.0f, "Hide Selector"},  // 277
    {kLeaf, 0, 277, -1, 279, -1, -1, -1, 63, 0.0f, "Hide Behind Cover"},  // 278
    {kIf, 1, 277, 280, 281, -1, 85, -1, -1, 0.0f, "ConditionalNode - Hide Near Player"},  // 279
    {kLeaf, 0, 279, -1, -1, -1, 86, 87, 64, 0.0f, "Hide Near Player"},  // 280
    {kLeaf, 0, 277, -1, 282, -1, -1, -1, 65, 0.0f, "Find Hiding Place"},  // 281
    {kForceSuccess, 0, 277, -1, -1, -1, -1, -1, -1, 0.0f, "Force Success"},  // 282
    {kParallel, 0, 276, 284, -1, -1, -1, -1, -1, 0.0f, "Hide Parallel"},  // 283
    {kLeaf, 0, 283, -1, 285, -1, -1, -1, 66, 0.0f, "Track Target"},  // 284
    {kLeaf, 0, 283, -1, 286, -1, 13, 69, 67, 0.0f, "Turn Around"},  // 285
    {kLeaf, 0, 283, -1, -1, -1, -1, -1, 68, 0.0f, "Hide"},  // 286
    {kRoot, 0, -1, 288, -1, -1, -1, -1, 14, 0.0f, "Root - Flee"},  // 287
    {kContext, 0, 287, 289, -1, -1, -1, -1, 10, 0.0f, "Flee Context"},  // 288
    {kSequence, 0, 288, 290, -1, -1, -1, -1, -1, 0.0f, "Panic Sequence"},  // 289
    {kIf, 0, 289, 291, 292, -1, 88, -1, -1, 0.0f, "RandomNode - Panic"},  // 290
    {kLeaf, 0, 290, -1, -1, -1, -1, -1, 69, 0.0f, "Panic"},  // 291
    {kRepeat, 3, 289, 293, -1, -1, -1, -1, -1, 0.001f, "Flee Repeat"},  // 292
    {kSequence, 0, 292, 294, -1, -1, -1, -1, -1, 0.0f, "Flee Sequence"},  // 293
    {kEval, 0, 293, -1, 295, -1, 89, -1, -1, 0.0f, "Start Flee"},  // 294
    {kIf, 0, 293, 296, 303, -1, 90, -1, -1, 0.0f, "ConditionalNode - Flee Selector"},  // 295
    {kFallback, 0, 295, 297, -1, -1, -1, -1, -1, 0.0f, "Flee Selector"},  // 296
    {kLeaf, 0, 296, -1, 298, -1, -1, -1, 70, 0.0f, "Flee To Ally"},  // 297
    {kLeaf, 0, 296, -1, 299, -1, -1, -1, 71, 0.0f, "Flee Through Door"},  // 298
    {kLeaf, 0, 296, -1, 300, -1, -1, -1, 63, 0.0f, "Flee To Cover"},  // 299
    {kLeaf, 0, 296, -1, 301, -1, -1, -1, 65, 0.0f, "Flee"},  // 300
    {kLeaf, 0, 296, -1, 302, -1, 4, -1, 65, 0.0f, "Unrestricted Flee"},  // 301
    {kEval, 0, 296, -1, -1, -1, 91, -1, -1, 0.0f, "Boost Confidence"},  // 302
    {kParallel, 0, 293, 304, -1, -1, -1, -1, -1, 0.0f, "Hide Parallel"},  // 303
    {kLeaf, 0, 303, -1, 305, -1, -1, -1, 66, 0.0f, "Track Target"},  // 304
    {kLeaf, 0, 303, -1, 306, -1, 13, 69, 67, 0.0f, "Turn Around"},  // 305
    {kFallback, 0, 303, 307, -1, -1, -1, -1, -1, 0.0f, "Hide Selector"},  // 306
    {kLeaf, 0, 306, -1, 308, -1, -1, -1, 68, 0.0f, "Hide"},  // 307
    {kEval, 0, 306, -1, -1, -1, 92, -1, -1, 0.0f, "Boost Confidence"},  // 308
    {kRoot, 0, -1, 310, -1, -1, -1, -1, 15, 0.0f, "Root - Search"},  // 309
    {kContext, 0, 309, 311, -1, -1, -1, -1, 11, 0.0f, "Search Context"},  // 310
    {kSequence, 0, 310, 312, -1, -1, -1, -1, -1, 0.0f, "Search Sequence"},  // 311
    {kFallback, 0, 311, 313, 318, -1, -1, -1, -1, 0.0f, "Search Start Selector"},  // 312
    {kIf, 1, 312, 314, 315, -1, 93, -1, -1, 0.0f, "ConditionalNode - Wait to Start Search"},  // 313
    {kIdle, 0, 313, -1, -1, -1, 94, -1, -1, 0.0f, "Wait to Start Search"},  // 314
    {kIf, 1, 312, 316, 317, -1, 95, -1, -1, 0.0f, "ConditionalNode - Take Cover"},  // 315
    {kLeaf, 0, 315, -1, -1, -1, -1, -1, 72, 0.0f, "Take Cover"},  // 316
    {kForceSuccess, 0, 312, -1, -1, -1, -1, -1, -1, 0.0f, "Force Success"},  // 317
    {kRepeat, 3, 311, 319, -1, -1, -1, -1, -1, 0.001f, "Search Repeat"},  // 318
    {kParallel, 0, 318, 320, -1, -1, -1, -1, -1, 0.0f, "Search Parallel"},  // 319
    {kSequence, 0, 319, 321, 338, -1, -1, -1, -1, 0.0f, "Search Sequence"},  // 320
    {kFallback, 0, 320, 322, 330, -1, -1, -1, -1, 0.0f, "Search Selector"},  // 321
    {kLeaf, 0, 321, -1, 323, -1, 5, -1, 73, 0.0f, "Search Location"},  // 322
    {kLeaf, 0, 321, -1, 324, -1, 5, -1, 74, 0.0f, "Search"},  // 323
    {kLeaf, 0, 321, -1, 325, -1, 4, -1, 73, 0.0f, "Search Unimportant Location"},  // 324
    {kLeaf, 0, 321, -1, 326, -1, 4, -1, 75, 0.0f, "Search Wander"},  // 325
    {kLeaf, 0, 321, -1, 327, -1, 4, -1, 76, 0.0f, "Search Center"},  // 326
    {kSequence, 0, 321, 328, -1, -1, -1, -1, -1, 0.0f, "Idle Sequence"},  // 327
    {kLeaf, 0, 327, -1, 329, -1, 59, -1, 43, 0.0f, "Search Idle"},  // 328
    {kForceFail, 0, 327, -1, -1, -1, -1, -1, -1, 0.0f, "Fail Search"},  // 329
    {kFallback, 0, 320, 331, 337, -1, -1, -1, -1, 0.0f, "Investigate Selector"},  // 330
    {kIf, 1, 330, 332, 333, -1, 96, -1, -1, 0.0f, "ConditionalNode - Investigating From Cover"},  // 331
    {kLeaf, 0, 331, -1, -1, -1, 97, -1, 77, 0.0f, "Investigating From Cover"},  // 332
    {kLeaf, 0, 330, -1, 334, -1, -1, -1, 78, 0.0f, "Investigating Door"},  // 333
    {kIf, 1, 330, 335, 336, -1, 98, -1, -1, 0.0f, "ConditionalNode - Investigating"},  // 334
    {kIdle, 0, 334, -1, -1, -1, -1, -1, -1, 2.5f, "Investigating"},  // 335
    {kIdle, 0, 330, -1, -1, -1, -1, -1, -1, 1.0f, "Looking"},  // 336
    {kDo, 0, 320, -1, -1, -1, 99, -1, -1, 0.0f, "!Clear Cover Location"},  // 337
    {kEvalEach, 0, 319, -1, -1, -1, 100, -1, -1, 0.0f, "!Find Search Location"},  // 338
    {kRoot, 0, -1, 340, -1, -1, -1, -1, 16, 0.0f, "Root - Grenade"},  // 339
    {kContext, 0, 339, 341, -1, -1, -1, -1, 12, 0.0f, "Grenade Context"},  // 340
    {kRepeat, 3, 340, 342, -1, -1, -1, -1, -1, 0.001f, "Grenade Repeat"},  // 341
    {kFallback, 0, 341, 343, -1, -1, -1, -1, -1, 0.0f, "Grenade Attack Selector"},  // 342
    {kIf, 1, 342, 344, 345, -1, 101, -1, -1, 0.0f, "RandomNode - Throw Grenade"},  // 343
    {kLeaf, 0, 343, -1, -1, -1, -1, -1, 79, 0.0f, "Throw Grenade"},  // 344
    {kIf, 1, 342, 346, 347, -1, 102, -1, -1, 0.0f, "ConditionalNode - Throw Grenade Advancing"},  // 345
    {kLeaf, 0, 345, -1, -1, -1, -1, -1, 79, 0.0f, "Throw Grenade Advancing"},  // 346
    {kLeaf, 0, 342, -1, 348, -1, -1, -1, 80, 0.0f, "Flush Target"},  // 347
    {kLeaf, 0, 342, -1, 349, -1, -1, -1, 81, 0.0f, "Throw Grenade At Group"},  // 348
    {kIdle, 0, 342, -1, -1, -1, -1, -1, -1, 0.5f, "Grenade Idle"},  // 349
    {kRoot, 0, -1, 351, -1, -1, -1, -1, 17, 0.0f, "Root - Throw"},  // 350
    {kContext, 0, 350, 352, -1, -1, -1, -1, 13, 0.0f, "Throw Context"},  // 351
    {kRepeat, 3, 351, 353, -1, -1, -1, -1, -1, 0.001f, "Throw Repeat"},  // 352
    {kFallback, 0, 352, 354, -1, -1, -1, -1, -1, 0.0f, "Throw Attack Selector"},  // 353
    {kIf, 1, 353, 355, 356, -1, 103, -1, -1, 0.0f, "RandomNode - Throw"},  // 354
    {kLeaf, 0, 354, -1, -1, -1, -1, -1, 82, 0.0f, "Throw"},  // 355
    {kIdle, 0, 353, -1, -1, -1, -1, -1, -1, 0.5f, "Throw Idle"},  // 356
    {kRoot, 0, -1, 358, -1, -1, -1, -1, 18, 0.0f, "Root - Block"},  // 357
    {kContext, 0, 357, 359, -1, -1, -1, -1, 14, 0.0f, "Block Context"},  // 358
    {kSelectIndex, 0, 358, 360, -1, 104, -1, -1, -1, 0.0f, "Block/Parry Selector"},  // 359
    {kRepeat, 3, 359, 361, 375, -1, -1, -1, -1, 0.001f, "Block Repeat"},  // 360
    {kFallback, 0, 360, 362, -1, -1, -1, -1, -1, 0.0f, "Block Selector"},  // 361
    {kIf, 1, 361, 363, 366, -1, 105, -1, -1, 0.0f, "RandomNode - Block Attack"},  // 362
    {kLeaf, 0, 362, 364, -1, -1, -1, -1, 83, 0.0f, "Block Attack"},  // 363
    {kIf, 1, 363, 365, -1, -1, 106, -1, -1, 0.0f, "RandomNode - Bash"},  // 364
    {kLeaf, 0, 364, -1, -1, -1, -1, -1, 84, 0.0f, "Bash"},  // 365
    {kIf, 1, 361, 367, 368, -1, 107, -1, -1, 0.0f, "RandomNode - Offensive Bash"},  // 366
    {kLeaf, 0, 366, -1, -1, -1, -1, -1, 84, 0.0f, "Offensive Bash"},  // 367
    {kIf, 1, 361, 369, 372, -1, 108, -1, -1, 0.0f, "RandomNode - Block"},  // 368
    {kLeaf, 0, 368, 370, -1, -1, -1, -1, 85, 0.0f, "Block"},  // 369
    {kIf, 1, 369, 371, -1, -1, 106, -1, -1, 0.0f, "RandomNode - Bash"},  // 370
    {kLeaf, 0, 370, -1, -1, -1, -1, -1, 84, 0.0f, "Bash"},  // 371
    {kIf, 1, 361, 373, 374, -1, 109, -1, -1, 0.0f, "RandomNode - Block Threat"},  // 372
    {kLeaf, 0, 372, -1, -1, -1, -1, -1, 86, 0.0f, "Block Threat"},  // 373
    {kIdle, 0, 361, -1, -1, -1, -1, -1, -1, 0.25f, "Block Idle"},  // 374
    {kRepeat, 3, 359, 376, -1, -1, -1, -1, -1, 0.001f, "Parry Repeat"},  // 375
    {kFallback, 0, 375, 377, -1, -1, -1, -1, -1, 0.0f, "Parry Selector"},  // 376
    {kIf, 1, 376, 378, 379, -1, 110, -1, -1, 0.0f, "RandomNode - Parry"},  // 377
    {kLeaf, 0, 377, -1, -1, -1, -1, -1, 87, 0.0f, "Parry"},  // 378
    {kIdle, 0, 376, -1, -1, -1, -1, -1, -1, 0.1f, "Parry Idle"},  // 379
    {kRoot, 0, -1, 381, -1, -1, -1, -1, 19, 0.0f, "Root - Melee"},  // 380
    {kContext, 0, 380, 382, -1, -1, -1, -1, 15, 0.0f, "Melee Context"},  // 381
    {kRepeat, 3, 381, 383, -1, -1, -1, -1, -1, 0.001f, "Attack Repeat"},  // 382
    {kFallback, 0, 382, 384, -1, -1, -1, -1, -1, 0.0f, "Attack Selector"},  // 383
    {kIf, 1, 383, 385, 386, -1, 111, -1, -1, 0.0f, "RandomNode - Special Attack"},  // 384
    {kLeaf, 0, 384, -1, -1, -1, -1, -1, 88, 0.0f, "Special Attack"},  // 385
    {kIf, 1, 383, 387, 388, -1, 112, -1, -1, 0.0f, "RandomNode - Attack"},  // 386
    {kLeaf, 0, 386, -1, -1, -1, -1, -1, 89, 0.0f, "Attack"},  // 387
    {kIf, 1, 383, 389, 390, -1, 113, -1, -1, 0.0f, "RandomNode - RetargetAttack"},  // 388
    {kLeaf, 0, 388, -1, -1, -1, -1, -1, 90, 0.0f, "RetargetAttack"},  // 389
    {kIf, 1, 383, 391, 392, -1, 114, -1, -1, 0.0f, "ConditionalNode - Attack Idle"},  // 390
    {kIdle, 0, 390, -1, -1, -1, -1, -1, -1, 0.25f, "Attack Idle"},  // 391
    {kIdle, 0, 383, -1, -1, -1, -1, -1, -1, 0.05f, "Attack Idle Quick"},  // 392
    {kRoot, 0, -1, 394, -1, -1, -1, -1, 20, 0.0f, "Root - MovementRequest"},  // 393
    {kContext, 0, 393, 395, -1, -1, -1, -1, 16, 0.0f, "Movement Request Context"},  // 394
    {kWaitEvent, 0, 394, 396, -1, -1, -1, -1, 1, 0.0f, "Wait For Movement Request"},  // 395
    {kSequence, 0, 395, 397, -1, -1, -1, -1, -1, 0.0f, "Acquire Movement Resource Sequence"},  // 396
    {kIf, 0, 396, 398, 399, -1, 115, -1, -1, 0.0f, "ConditionalNode - Check Movement Request Disabled"},  // 397
    {kEval, 0, 397, -1, -1, -1, 116, -1, -1, 0.0f, "Check Movement Request Disabled"},  // 398
    {kAcquire, 0, 396, 400, -1, -1, -1, -1, 1, 5.0f, "Acquire Movement Resource"},  // 399
    {kLeaf, 0, 399, -1, -1, -1, -1, -1, 91, 0.0f, "Movement Request"},  // 400
    {kRoot, 0, -1, 402, -1, -1, -1, -1, 21, 0.0f, "Root - CheckUnreachableTarget"},  // 401
    {kSequence, 0, 401, 403, -1, -1, -1, -1, -1, 0.0f, "Check Unreachable Target Sequence"},  // 402
    {kIf, 0, 402, 404, 405, -1, 117, -1, -1, 0.0f, "ConditionalNode - Check Unreachable Target Initial"},  // 403
    {kLeaf, 0, 403, -1, -1, -1, -1, -1, 92, 0.0f, "Check Unreachable Target Initial"},  // 404
    {kWaitEvent, 0, 402, 406, -1, -1, -1, -1, 2, 0.0f, "!Wait For Unreachable Target Event"},  // 405
    {kLeaf, 0, 405, -1, -1, -1, -1, -1, 92, 0.0f, "Check Unreachable Target"},  // 406
    {kRoot, 0, -1, 408, -1, -1, -1, -1, 22, 0.0f, "Root - FindValidLocation"},  // 407
    {kSelectFirstTrue, 0, 407, 409, -1, -1, -1, -1, -1, 0.0f, "Find Valid Location Selector"},  // 408
    {kLeaf, 0, 408, -1, 410, 118, -1, -1, 93, 0.0f, "Find Valid Location"},  // 409
    {kLeaf, 0, 408, -1, 411, 119, -1, -1, 94, 0.0f, "Find Valid Large Actor Location"},  // 410
    {kLeaf, 0, 408, -1, -1, 4, -1, -1, 95, 0.0f, "Find Valid Navmesh Location"},  // 411
    {kRoot, 0, -1, 413, -1, -1, -1, -1, 23, 0.0f, "Root - ReturnToCombatArea"},  // 412
    {kLeaf, 0, 412, -1, -1, -1, -1, -1, 96, 0.0f, "Return To Combat Area"},  // 413
    {kRoot, 0, -1, 415, -1, -1, -1, -1, 24, 0.0f, "Root - AcquireObject"},  // 414
    {kRepeat, 3, 414, 416, -1, -1, -1, -1, -1, 0.25f, "!Acquire Object Repeat"},  // 415
    {kContext, 0, 415, 417, -1, -1, -1, -1, 17, 0.0f, "Acquire Object Context"},  // 416
    {kSequence, 0, 416, 418, -1, -1, -1, -1, -1, 0.0f, "Find Object Sequence"},  // 417
    {kLeaf, 0, 417, -1, 419, -1, -1, -1, 97, 0.0f, "Find Object"},  // 418
    {kAcquire, 4, 417, 420, -1, -1, -1, -1, 1, 3.0f, "Acquire Movement Resource"},  // 419
    {kSelectIndex, 0, 419, 421, -1, 120, -1, -1, -1, 0.0f, "Acquire Object Selector"},  // 420
    {kSequence, 0, 420, 422, 429, -1, -1, -1, -1, 0.0f, "Acquire Weapon Sequence"},  // 421
    {kLeaf, 0, 421, -1, 423, -1, 121, -1, 98, 0.0f, "Move to Weapon"},  // 422
    {kAcquire, 4, 421, 424, -1, -1, -1, -1, 0, 3.0f, "Acquire Action Resource"},  // 423
    {kSequence, 0, 423, 425, -1, -1, -1, -1, -1, 0.0f, "Acquire Weapon/Ammo Sequence"},  // 424
    {kLeaf, 0, 424, -1, 426, -1, 122, -1, 99, 0.0f, "Acquire Weapon"},  // 425
    {kIf, 0, 424, 427, 428, -1, 123, -1, -1, 0.0f, "ConditionalNode - Acquire Ammo"},  // 426
    {kLeaf, 0, 426, -1, -1, -1, 124, -1, 99, 0.0f, "Acquire Ammo"},  // 427
    {kIdle, 0, 424, -1, -1, -1, -1, -1, -1, 0.01f, "Acquire Idle"},  // 428
    {kSequence, 0, 420, 430, -1, -1, -1, -1, -1, 0.0f, "Acquire Furniture Sequence"},  // 429
    {kIf, 0, 429, 431, 432, -1, 123, -1, -1, 0.0f, "ConditionalNode - Acquire Furniture Object"},  // 430
    {kLeaf, 0, 430, -1, -1, -1, 124, -1, 99, 0.0f, "Acquire Furniture Object"},  // 431
    {kLeaf, 0, 429, -1, 433, -1, 122, -1, 100, 0.0f, "Acquire Furniture"},  // 432
    {kIf, 0, 429, 434, 435, -1, 125, -1, -1, 0.0f, "ConditionalNode - Use Turret"},  // 433
    {kLeaf, 0, 433, -1, -1, -1, -1, -1, 101, 0.0f, "Use Turret"},  // 434
    {kIdle, 0, 429, -1, -1, -1, -1, -1, -1, 0.01f, "Acquire Idle"},  // 435
    {kRoot, 0, -1, 437, -1, -1, -1, -1, 25, 0.0f, "Root - Combat"},  // 436
    {kParallel, 0, 436, 438, -1, -1, -1, -1, -1, 0.0f, "Combat Parallel"},  // 437
    {kLink, 0, 437, -1, 439, -1, -1, -1, 64, 0.0f, "Movement Link"},  // 438
    {kLink, 0, 437, -1, -1, -1, -1, -1, 0, 0.0f, "Action Link"},  // 439
    {kRoot, 0, -1, 441, -1, -1, -1, -1, 26, 0.0f, "Root - LowCombat"},  // 440
    {kRepeat, 3, 440, 442, -1, -1, -1, -1, -1, 0.001f, "Low Combat Repeat"},  // 441
    {kDynamicSelect, 0, 441, 443, -1, -1, -1, -1, -1, 1.0f, "!Low Combat Selector"},  // 442
    {kLink, 0, 442, -1, 444, 126, -1, -1, 287, 0.0f, "Flee Link"},  // 443
    {kLink, 0, 442, -1, 445, 23, -1, -1, 412, 0.0f, "Return to Combat Area Link"},  // 444
    {kLeaf, 0, 442, -1, 446, 127, -1, -1, 102, 0.0f, "Attack"},  // 445
    {kLeaf, 0, 442, -1, 447, 128, -1, -1, 103, 0.0f, "Pursue"},  // 446
    {kLink, 0, 442, -1, -1, 129, -1, -1, 309, 0.0f, "Search Link"},  // 447
};

// what the trees ask New Vegas's side; `attacker` and `target` are left out of the arguments
struct Mind
{
    virtual ~Mind() {}
    virtual float Missing(const char*) { return 0.f; }
    virtual float Assign() { return Missing("Assign"); }
    virtual float BackoffChance() { return Missing("BackoffChance"); }
    virtual float BoostConfidence() { return Missing("BoostConfidence"); }
    virtual float CalcAdjustRangeChance() { return Missing("CalcAdjustRangeChance"); }
    virtual float CalcBashChance() { return Missing("CalcBashChance"); }
    virtual float CalcBlockAttackChance() { return Missing("CalcBlockAttackChance"); }
    virtual float CalcBlockChance() { return Missing("CalcBlockChance"); }
    virtual float CalcBlockThreatChance() { return Missing("CalcBlockThreatChance"); }
    virtual float CalcCircleChance() { return Missing("CalcCircleChance"); }
    virtual float CalcCircleDistantChance() { return Missing("CalcCircleDistantChance"); }
    virtual float CalcCrouchChance() { return Missing("CalcCrouchChance"); }
    virtual float CalcFallbackChance() { return Missing("CalcFallbackChance"); }
    virtual float CalcMeleeAttackChance() { return Missing("CalcMeleeAttackChance"); }
    virtual float CalcMeleeRetargetAttackChance() { return Missing("CalcMeleeRetargetAttackChance"); }
    virtual float CalcOffensiveBashChance() { return Missing("CalcOffensiveBashChance"); }
    virtual float CalcParryChance() { return Missing("CalcParryChance"); }
    virtual float CalcRangedGunAttackChance() { return Missing("CalcRangedGunAttackChance"); }
    virtual float CalcRangedGunReloadBehindCoverChance() { return Missing("CalcRangedGunReloadBehindCoverChance"); }
    virtual float CalcRangedMovementWaitTime() { return Missing("CalcRangedMovementWaitTime"); }
    virtual float CalcSearchStartWaitTime() { return Missing("CalcSearchStartWaitTime"); }
    virtual float CalcSpecialAttackChance() { return Missing("CalcSpecialAttackChance"); }
    virtual float CalcStrafeChance() { return Missing("CalcStrafeChance"); }
    virtual float CalculateDistanceSquared() { return Missing("CalculateDistanceSquared"); }
    virtual float CanEquip() { return Missing("CanEquip"); }
    virtual float CanFly() { return Missing("CanFly"); }
    virtual float CanMeleeAttack() { return Missing("CanMeleeAttack"); }
    virtual float CanMove() { return Missing("CanMove"); }
    virtual float ChargePastRoarChance() { return Missing("ChargePastRoarChance"); }
    virtual float ChargingMovement_CalcAOEAttackChance() { return Missing("ChargingMovement_CalcAOEAttackChance"); }
    virtual float ChargingMovement_CalcAllowSprintChance() { return Missing("ChargingMovement_CalcAllowSprintChance"); }
    virtual float ChargingMovement_CalcFlipDynamicObjectChance() { return Missing("ChargingMovement_CalcFlipDynamicObjectChance"); }
    virtual float ChargingMovement_CalcFlipVeryNearDynamicObjectChance() { return Missing("ChargingMovement_CalcFlipVeryNearDynamicObjectChance"); }
    virtual float ChargingMovement_CalcInitialStompRoarChance() { return Missing("ChargingMovement_CalcInitialStompRoarChance"); }
    virtual float ChargingMovement_CalcRelentChance(float = 0.f) { return Missing("ChargingMovement_CalcRelentChance"); }
    virtual float ChargingMovement_CalcSideswipeChance() { return Missing("ChargingMovement_CalcSideswipeChance"); }
    virtual float ChargingMovement_CheckDisengage() { return Missing("ChargingMovement_CheckDisengage"); }
    virtual float ChargingMovement_CheckShouldFlipThrow(float = 0.f) { return Missing("ChargingMovement_CheckShouldFlipThrow"); }
    virtual float CheckCombatArea() { return Missing("CheckCombatArea"); }
    virtual float CheckEquipmentChanged() { return Missing("CheckEquipmentChanged"); }
    virtual float CheckFlag(float = 0.f) { return Missing("CheckFlag"); }
    virtual float CheckForNewSearchLocation() { return Missing("CheckForNewSearchLocation"); }
    virtual float CheckShouldAvoid() { return Missing("CheckShouldAvoid"); }
    virtual float CheckShouldDistract() { return Missing("CheckShouldDistract"); }
    virtual float CheckShouldDodge() { return Missing("CheckShouldDodge"); }
    virtual float CheckShouldEvade() { return Missing("CheckShouldEvade"); }
    virtual float CheckShouldFlee() { return Missing("CheckShouldFlee"); }
    virtual float CheckShouldHide() { return Missing("CheckShouldHide"); }
    virtual float CheckShouldReload() { return Missing("CheckShouldReload"); }
    virtual float CheckShouldSearch() { return Missing("CheckShouldSearch"); }
    virtual float CheckShouldStalk() { return Missing("CheckShouldStalk"); }
    virtual float CheckShouldUseCover() { return Missing("CheckShouldUseCover"); }
    virtual float ClearRequest() { return Missing("ClearRequest"); }
    virtual float ClearTimer() { return Missing("ClearTimer"); }
    virtual float CloseMovement_CheckOutOfPosition() { return Missing("CloseMovement_CheckOutOfPosition"); }
    virtual float CloseMovement_CheckOutOfRange() { return Missing("CloseMovement_CheckOutOfRange"); }
    virtual float CloseMovement_CheckShouldFallbackToRanged() { return Missing("CloseMovement_CheckShouldFallbackToRanged"); }
    virtual float CombatBlackboardDisableMovementRequestFlag() { return Missing("CombatBlackboardDisableMovementRequestFlag"); }
    virtual float CountAboveZero() { return Missing("CountAboveZero"); }
    virtual float CoverShouldFail() { return Missing("CoverShouldFail"); }
    virtual float Cover_CalcBlindFireChance() { return Missing("Cover_CalcBlindFireChance"); }
    virtual float Cover_CalcChangeCoverChance() { return Missing("Cover_CalcChangeCoverChance"); }
    virtual float Cover_CalcChangePositionChance() { return Missing("Cover_CalcChangePositionChance"); }
    virtual float Cover_CalcChangeStanceChance() { return Missing("Cover_CalcChangeStanceChance"); }
    virtual float Cover_CalcCoverAdvanceChance() { return Missing("Cover_CalcCoverAdvanceChance"); }
    virtual float Cover_CalcCoverFlankChance() { return Missing("Cover_CalcCoverFlankChance"); }
    virtual float Cover_CalcCoverPairedRushChance() { return Missing("Cover_CalcCoverPairedRushChance"); }
    virtual float Cover_ShouldMoveInCover() { return Missing("Cover_ShouldMoveInCover"); }
    virtual float Cover_UpdateCoverLocationData() { return Missing("Cover_UpdateCoverLocationData"); }
    virtual float DelayDisengage() { return Missing("DelayDisengage"); }
    virtual float EquipItem() { return Missing("EquipItem"); }
    virtual float EquipSlotCount() { return Missing("EquipSlotCount"); }
    virtual float FindAttackLocationFailedTimeStampKey() { return Missing("FindAttackLocationFailedTimeStampKey"); }
    virtual float FirstObject() { return Missing("FirstObject"); }
    virtual float Flag26IsSet() { return Missing("Flag26IsSet"); }
    virtual float Flee_CheckShouldFlee() { return Missing("Flee_CheckShouldFlee"); }
    virtual float Flee_StartFlee() { return Missing("Flee_StartFlee"); }
    virtual float FlyState() { return Missing("FlyState"); }
    virtual float GetAttackType() { return Missing("GetAttackType"); }
    virtual float GetEquipmentType() { return Missing("GetEquipmentType"); }
    virtual float GetTargetIdentified() { return Missing("GetTargetIdentified"); }
    virtual float GetTargetObserved() { return Missing("GetTargetObserved"); }
    virtual float GetWeaponType(float = 0.f) { return Missing("GetWeaponType"); }
    virtual float GoCloseChance() { return Missing("GoCloseChance"); }
    virtual float Grenade_CalcThrowChance() { return Missing("Grenade_CalcThrowChance"); }
    virtual float HasCoverLocation() { return Missing("HasCoverLocation"); }
    virtual float HasInvalidLocation() { return Missing("HasInvalidLocation"); }
    virtual float HasSecondObject() { return Missing("HasSecondObject"); }
    virtual float HidingBlackboardFlag() { return Missing("HidingBlackboardFlag"); }
    virtual float InitialFlourishBlackboardFlag() { return Missing("InitialFlourishBlackboardFlag"); }
    virtual float IsEquippingItem() { return Missing("IsEquippingItem"); }
    virtual float IsInCombatFurniture() { return Missing("IsInCombatFurniture"); }
    virtual float IsOnInvalidTriangle() { return Missing("IsOnInvalidTriangle"); }
    virtual float IsOnWaterTriangle() { return Missing("IsOnWaterTriangle"); }
    virtual float LifeStateIs8() { return Missing("LifeStateIs8"); }
    virtual float LowCombatFlag() { return Missing("LowCombatFlag"); }
    virtual float NoShield() { return Missing("NoShield"); }
    virtual float ObjectIsFurniture() { return Missing("ObjectIsFurniture"); }
    virtual float OptimalRange() { return Missing("OptimalRange"); }
    virtual float Player() { return Missing("Player"); }
    virtual float ProcessThreats() { return Missing("ProcessThreats"); }
    virtual float QEquippedItem() { return Missing("QEquippedItem"); }
    virtual float QUnreachableTargetCount() { return Missing("QUnreachableTargetCount"); }
    virtual float RandomBoolChance(float = 0.f) { return Missing("RandomBoolChance"); }
    virtual float RangedMovement_CheckOutOfRange() { return Missing("RangedMovement_CheckOutOfRange"); }
    virtual float RetrievePath() { return Missing("RetrievePath"); }
    virtual float SearchLocationKind() { return Missing("SearchLocationKind"); }
    virtual float SecondObject() { return Missing("SecondObject"); }
    virtual float SecondsInCover() { return Missing("SecondsInCover"); }
    virtual float SetTimer(float = 0.f) { return Missing("SetTimer"); }
    virtual float StanceIsCover() { return Missing("StanceIsCover"); }
    virtual float TargetBeyondThrowRange() { return Missing("TargetBeyondThrowRange"); }
    virtual float Throw_CalcThrowChance() { return Missing("Throw_CalcThrowChance"); }
    virtual float TimeNow() { return Missing("TimeNow"); }
    virtual float WantsToDraw() { return Missing("WantsToDraw"); }
    float Ask(int e)
    {
        switch (e)
        {
        case 0: return (float)(EquipSlotCount());
        case 1: return (float)(!(CheckEquipmentChanged()));
        case 2: return (float)(CanEquip());
        case 3: return (float)(GetEquipmentType());
        case 4: return (float)(1.0f);
        case 5: return (float)(2.0f);
        case 6: return (float)(GetWeaponType(QEquippedItem()));
        case 7: return (float)(3.0f);
        case 8: return (float)(4.0f);
        case 9: return (float)(7.0f);
        case 10: return (float)(EquipItem());
        case 11: return (float)(6.0f);
        case 12: return (float)(8.0f);
        case 13: return (float)(0.0f);
        case 14: return (float)(GetAttackType());
        case 15: return (float)(RandomBoolChance(CalcRangedGunAttackChance()));
        case 16: return (float)(CheckShouldReload());
        case 17: return (float)(RandomBoolChance(CalcRangedGunReloadBehindCoverChance()));
        case 18: return (float)(!(IsEquippingItem()));
        case 19: return (float)(!(CanMove()));
        case 20: return (float)(10000.0f);
        case 21: return (float)((CanFly() || (FlyState() != 0.0f)));
        case 22: return (float)(HasInvalidLocation());
        case 23: return (float)(!(CheckCombatArea()));
        case 24: return (float)((CheckShouldFlee() || LifeStateIs8()));
        case 25: return (float)(CheckShouldHide());
        case 26: return (float)(CheckShouldSearch());
        case 27: return (float)((OptimalRange() > 1024.0f));
        case 28: return (float)(!(WantsToDraw()));
        case 29: return (float)(RangedMovement_CheckOutOfRange());
        case 30: return (float)(CalcStrafeChance());
        case 31: return (float)(CalcAdjustRangeChance());
        case 32: return (float)(RandomBoolChance(CalcCrouchChance()));
        case 33: return (float)(CalcRangedMovementWaitTime());
        case 34: return (float)(!(HasCoverLocation()));
        case 35: return (float)((SecondsInCover() < 1.0f));
        case 36: return (float)(0.5f);
        case 37: return (float)(Cover_CalcBlindFireChance());
        case 38: return (float)(CoverShouldFail());
        case 39: return (float)(Cover_UpdateCoverLocationData());
        case 40: return (float)(Cover_ShouldMoveInCover());
        case 41: return (float)(Cover_CalcCoverPairedRushChance());
        case 42: return (float)(Cover_CalcCoverFlankChance());
        case 43: return (float)(Cover_CalcCoverAdvanceChance());
        case 44: return (float)(HasCoverLocation());
        case 45: return (float)(Cover_CalcChangeStanceChance());
        case 46: return (float)(Cover_CalcChangePositionChance());
        case 47: return (float)(Cover_CalcChangeCoverChance());
        case 48: return (float)(1024.0f);
        case 49: return (float)(FindAttackLocationFailedTimeStampKey());
        case 50: return (float)(TimeNow());
        case 51: return (float)(!(ProcessThreats()));
        case 52: return (float)(CheckShouldEvade());
        case 53: return (float)(CheckShouldDodge());
        case 54: return (float)(CheckShouldUseCover());
        case 55: return (float)(CheckShouldAvoid());
        case 56: return (float)(CloseMovement_CheckOutOfRange());
        case 57: return (float)(CloseMovement_CheckShouldFallbackToRanged());
        case 58: return (float)(RandomBoolChance(CalcCircleDistantChance()));
        case 59: return (float)(0.25f);
        case 60: return (float)(CloseMovement_CheckOutOfPosition());
        case 61: return (float)(CalcFallbackChance());
        case 62: return (float)(CalcCircleChance());
        case 63: return (float)(RandomBoolChance(BackoffChance()));
        case 64: return (float)(CheckShouldStalk());
        case 65: return (float)(CheckShouldDistract());
        case 66: return (float)(RandomBoolChance(ChargingMovement_CalcInitialStompRoarChance()));
        case 67: return (float)(25.0f);
        case 68: return (float)(InitialFlourishBlackboardFlag());
        case 69: return (float)(1.f);
        case 70: return (float)(RandomBoolChance(GoCloseChance()));
        case 71: return (float)(ClearTimer());
        case 72: return (float)(RandomBoolChance(ChargingMovement_CalcFlipVeryNearDynamicObjectChance()));
        case 73: return (float)(RandomBoolChance(ChargingMovement_CalcFlipDynamicObjectChance()));
        case 74: return (float)(RandomBoolChance(ChargingMovement_CalcAOEAttackChance()));
        case 75: return (float)(RandomBoolChance(ChargingMovement_CalcAllowSprintChance()));
        case 76: return (float)(RandomBoolChance(ChargePastRoarChance()));
        case 77: return (float)(SetTimer(0.0f));
        case 78: return (float)(5.0f);
        case 79: return (float)(RandomBoolChance(ChargingMovement_CalcSideswipeChance()));
        case 80: return (float)(RandomBoolChance(ChargingMovement_CalcRelentChance(0.f)));
        case 81: return (float)(ChargingMovement_CheckShouldFlipThrow(0.f));
        case 82: return (float)(ChargingMovement_CheckDisengage());
        case 83: return (float)(DelayDisengage());
        case 84: return (float)(HidingBlackboardFlag());
        case 85: return (float)(Flag26IsSet());
        case 86: return (float)(Player());
        case 87: return (float)(-192.0f);
        case 88: return (float)(RandomBoolChance(0.5f));
        case 89: return (float)(Flee_StartFlee());
        case 90: return (float)(Flee_CheckShouldFlee());
        case 91: return (float)(!(BoostConfidence()));
        case 92: return (float)(BoostConfidence());
        case 93: return (float)(!(GetTargetObserved()));
        case 94: return (float)(CalcSearchStartWaitTime());
        case 95: return (float)(!(GetTargetIdentified()));
        case 96: return (float)(StanceIsCover());
        case 97: return (float)(2.5f);
        case 98: return (float)((SearchLocationKind() > 2.0f));
        case 99: return (float)(Assign());
        case 100: return (float)(!(CheckForNewSearchLocation()));
        case 101: return (float)(RandomBoolChance(Grenade_CalcThrowChance()));
        case 102: return (float)(TargetBeyondThrowRange());
        case 103: return (float)(RandomBoolChance(Throw_CalcThrowChance()));
        case 104: return (float)(NoShield());
        case 105: return (float)(RandomBoolChance(CalcBlockAttackChance()));
        case 106: return (float)(RandomBoolChance(CalcBashChance()));
        case 107: return (float)(RandomBoolChance(CalcOffensiveBashChance()));
        case 108: return (float)(RandomBoolChance(CalcBlockChance()));
        case 109: return (float)(RandomBoolChance(CalcBlockThreatChance()));
        case 110: return (float)(RandomBoolChance(CalcParryChance()));
        case 111: return (float)(RandomBoolChance(CalcSpecialAttackChance()));
        case 112: return (float)(RandomBoolChance(CalcMeleeAttackChance()));
        case 113: return (float)(RandomBoolChance(CalcMeleeRetargetAttackChance()));
        case 114: return (float)(CanMeleeAttack());
        case 115: return (float)(CheckFlag(CombatBlackboardDisableMovementRequestFlag()));
        case 116: return (float)(ClearRequest());
        case 117: return (float)((QUnreachableTargetCount() > 0.0f));
        case 118: return (float)(IsOnWaterTriangle());
        case 119: return (float)(IsOnInvalidTriangle());
        case 120: return (float)((ObjectIsFurniture() == 1.f));
        case 121: return (float)(RetrievePath());
        case 122: return (float)(FirstObject());
        case 123: return (float)(HasSecondObject());
        case 124: return (float)(SecondObject());
        case 125: return (float)(IsInCombatFurniture());
        case 126: return (float)(CheckShouldFlee());
        case 127: return (float)((!(LowCombatFlag()) && (CalculateDistanceSquared() < 4.0f)) + 6.0f);
        case 128: return (float)(!(LowCombatFlag()));
        case 129: return (float)(CountAboveZero());
        }
        return 0.f;
    }
};
}  // namespace f4
