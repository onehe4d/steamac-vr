// SPDX-License-Identifier: GPL-3.0-or-later
// Optical hand tracking onto the VR link (vrlink.h VRL_HAND): the joints relative to the grip pose, and whether the
// hand or its controller is the hand's input.
#pragma once
#include "session/vr_session.h"
#include "vrlink.h"

#include <optional>

namespace vrhost
{
// The VRL_HAND packet of a sample, with the joints relative to `grip` (the hand's grip pose at the sample's time): the
// guest puts them on the grip pose it predicts for its frame, so the hand moves at the controller pose rate and only
// the finger shapes are a sample old. Without a valid grip pose the packet carries no joints (VRL_HAND_VALID unset).
vrl_hand to_vrl_hand(const HandTracking &, const std::optional<TrackedPose> & grip, bool active);

// Whether the tracked hand, not a controller, is a hand's input after this sample: it becomes it when the headset
// sees the hand without a controller profile, stays it while the hand is out of view, and stops being it when the
// headset reports a controller for that hand again.
bool hand_input_active(bool was_active, const HandTracking &);
} // namespace vrhost
