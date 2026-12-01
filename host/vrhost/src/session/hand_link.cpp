// SPDX-License-Identifier: GPL-3.0-or-later
#include "session/hand_link.h"
#include "session/pose_history.h"

#include <algorithm>

namespace vrhost
{
static_assert(VRL_HAND_JOINTS == hand_joint_count);

vrl_hand to_vrl_hand(const HandTracking & h, const std::optional<TrackedPose> & grip, bool active)
{
	vrl_hand m{};
	m.h = {VRL_HAND, sizeof m};
	m.time = h.time;
	m.hand = h.hand ? 1 : 0;
	if (active)
		m.flags |= VRL_HAND_ACTIVE;
	if (not h.valid or not grip or not grip->orientation_valid or not grip->position_valid)
		return m;
	Pose to_grip = inverse(grip->pose);
	for (size_t i = 0; i < hand_joint_count; ++i)
	{
		Pose j = multiply(to_grip, h.joints[i].pose);
		auto & o = m.joint[i];
		std::copy(j.orientation.begin(), j.orientation.end(), o.orientation);
		std::copy(j.position.begin(), j.position.end(), o.position);
		o.radius = h.joints[i].radius;
	}
	m.flags |= VRL_HAND_VALID;
	return m;
}

bool hand_input_active(bool was_active, const HandTracking & h)
{
	if (h.controller)
		return false;
	return was_active or h.valid;
}
} // namespace vrhost
