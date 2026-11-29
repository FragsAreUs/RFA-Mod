// Guerrilla's looks for the markers the campaign plays (gp_marker_target_a, the world build's rfg_ copy), given with
// guerrilla_world's GuerrillaWorld_SetEffectLook (Armageddon draws a mesh effect at its own size and alpha, without a
// tint, and scales only its emitters by the turn effects_play gets). Guerrilla's, by kind (RM):
//   - a ground marker (objective_highlight_ground_marker_add 0xB2E1E0; the Transporter's end ring): each frame
//     (objective_highlight_ground_marker_update_render_cb 0xB2DD00) its meshes scaled to the radius x 0.65 over the
//     cylinder's 1.985 across, its alpha fl_parameter(the camera's distance squared, 0.25, 64, 0.3, 0.75) (the camera,
//     Rfg_camera +0x2C), no tint of its own (the district's, which every effect gets as it streams in);
//   - a hostage's marker (activity_house_arrest::enable_objective_highlights 0x76E3F0): played as it is, tinted
//     Highlight_colors[1], orange;
//   - an activity's marker (objective_highlight_activity_marker_add 0xB2E120: riding shotgun's start flares, a raid
//     informant's flare): played as it is, its meshes coloured Highlight_colors[3], green, each frame
//     (objective_highlight_activity_marker_update_render_cb 0xB2DCA0).
// Highlight_colors (0x16B2660): red 0.78 0 0, orange 0.9 0.3 0, blue 0.01 0.03 0.78, green 0.2 1 0.5.
#pragma once
#include "world/world_api.h"

namespace campaign::markers {

constexpr float kOrange[3] = {0.9f, 0.3f, 0.0f};
constexpr float kGreen[3] = {0.2f, 1.0f, 0.5f};

// The camera's place (Armageddon's camera manager 0x11B9C40 +0x2C, as guerrilla_world reads it).
inline const float* CameraPlace() { return reinterpret_cast<const float*>(0x11B9C6C); }

// A ground marker's look now (call it each frame while it shows: its alpha follows the camera).
inline void GroundMarkerLook(int effect, const float* at, float radius) {
    if (effect < 0 || !at) return;
    const float* camera = CameraPlace();
    float away2 = 0.0f;
    for (int i = 0; i < 3; ++i) away2 += (at[i] - camera[i]) * (at[i] - camera[i]);
    // fl_parameter(away2, 0.25, 64, 0.3, 0.75): 0.3 within 0.5 m, 0.75 from 8 m, straight between.
    const float t = away2 <= 0.25f ? 0.0f : away2 >= 64.0f ? 1.0f : (away2 - 0.25f) / (64.0f - 0.25f);
    GuerrillaWorld_SetEffectLook(static_cast<unsigned long>(effect), radius * 0.65f / 1.985f, 0.3f + t * 0.45f, nullptr);
}

// A marker played as it is (its own size, alpha 1) with a Highlight_colors tint (once, after effects_play).
inline void TintedMarkerLook(int effect, const float* tint) {
    if (effect < 0) return;
    GuerrillaWorld_SetEffectLook(static_cast<unsigned long>(effect), 1.0f, 1.0f, tint);
}

}  // namespace campaign::markers
