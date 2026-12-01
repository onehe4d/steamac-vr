// SPDX-License-Identifier: GPL-3.0-or-later
// Hand tracking onto the VR link (session/hand_link.h): joints relative to the grip pose, the hand/controller switch.
#include "check.h"
#include "session/hand_link.h"
#include "session/pose_history.h"
#include <cmath>

using namespace vrhost;

static bool near(float a, float b, float eps = 1e-5f)
{
	return std::abs(a - b) < eps;
}

int main()
{
	// a grip turned 90 degrees about +y, 1 m up; joint i sits at a known pose relative to it
	TrackedPose grip{.device = Device::left_grip,
	                 .time = 1000,
	                 .pose = {.orientation = {0, std::sin(float(M_PI) / 4), 0, std::cos(float(M_PI) / 4)}, .position = {0.3f, 1, -0.2f}},
	                 .orientation_valid = true,
	                 .position_valid = true};
	HandTracking h{.hand = 0, .time = 1000, .valid = true};
	for (size_t i = 0; i < hand_joint_count; ++i)
	{
		float a = 0.1f * float(i);
		Pose local{.orientation = {std::sin(a / 2), 0, 0, std::cos(a / 2)}, .position = {0.01f * float(i), -0.02f, 0.003f * float(i)}};
		h.joints[i] = {multiply(grip.pose, local), 0.001f * float(i)};
	}

	vrl_hand m = to_vrl_hand(h, grip, true);
	CHECK(m.h.type == VRL_HAND and m.h.size == sizeof(vrl_hand) and m.hand == 0 and m.time == 1000);
	CHECK(m.flags == (VRL_HAND_ACTIVE | VRL_HAND_VALID));
	for (size_t i = 0; i < hand_joint_count; ++i)
	{
		float a = 0.1f * float(i);
		const auto & j = m.joint[i];
		CHECK(near(j.position[0], 0.01f * float(i)) and near(j.position[1], -0.02f) and near(j.position[2], 0.003f * float(i)));
		CHECK(near(std::abs(j.orientation[0] * std::sin(a / 2) + j.orientation[3] * std::cos(a / 2)), 1));
		CHECK(near(j.radius, 0.001f * float(i)));
	}
	// the right hand, and no joints without a usable grip pose or tracked sample
	h.hand = 1;
	CHECK(to_vrl_hand(h, grip, false).hand == 1 and to_vrl_hand(h, grip, false).flags == VRL_HAND_VALID);
	CHECK(to_vrl_hand(h, std::nullopt, true).flags == VRL_HAND_ACTIVE);
	TrackedPose no_position = grip;
	no_position.position_valid = false;
	CHECK(to_vrl_hand(h, no_position, true).flags == VRL_HAND_ACTIVE);
	HandTracking lost = h;
	lost.valid = false;
	CHECK(to_vrl_hand(lost, grip, true).flags == VRL_HAND_ACTIVE);
	CHECK(to_vrl_hand(lost, grip, true).joint[5].position[0] == 0);
	// inverse() undoes a pose
	Pose back = multiply(inverse(grip.pose), grip.pose);
	CHECK(near(back.position[0], 0) and near(back.position[1], 0) and near(back.position[2], 0) and near(std::abs(back.orientation[3]), 1));

	// the switch: a seen hand without a controller takes over, stays while out of view, a controller takes back
	HandTracking seen{.valid = true}, unseen{}, held{.valid = false, .controller = true}, held_seen{.valid = true, .controller = true};
	CHECK(not hand_input_active(false, unseen));
	CHECK(hand_input_active(false, seen));
	CHECK(hand_input_active(true, unseen));
	CHECK(not hand_input_active(true, held));
	CHECK(not hand_input_active(false, held_seen)); // hands seen around a held controller (multimodal) stay on it
	return test_result("hands");
}
