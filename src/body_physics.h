#pragma once
#include <fieldwork/ragdoll.h>
#include <string.h>

// Resistance belongs at each joint, so a limb can swing with the body while
// resisting relative rotation. The torque cap still lets an impact fold it.
static void body_physics_resistance(fw_ragdoll_part_t *p, float stiffness, float damping, float torque) {
    p->joint.drive = (fw_joint_drive_t){.stiffness = stiffness,
                                        .damping = damping,
                                        .max_torque = torque,
                                        .center_swing = p->joint.type == FW_JOINT_BALL};
    p->joint.limits.soft_zone = .12f;
    p->joint.limits.stop_stiffness = 4 * stiffness;
    p->joint.limits.stop_damping = 2 * damping;
}

// Shared geometry, mass and passive joint resistance. The caller supplies the
// physical parent index, including when binding a severed branch.
static bool body_physics_part(const fw_rig_t *rig, unsigned k, fw_ragdoll_part_t *out) {
    unsigned count = fw_rig_joint_count(rig);
    int parent = fw_rig_parent(rig, k);
    const char *bone = fw_rig_joint_name(rig, k);
    fw_ragdoll_part_t p = {.bone = bone, .density = 1100, .damping = 1.2f};
    p.joint.type = FW_JOINT_BALL;
    p.joint.limits = fw_joint_range(-.4f, .4f);
    p.joint.limits.swing = true;
    p.joint.limits.cone = 1.05f;
    if (parent < 0) {
        p.shape = (fw_shape_t){.type = FW_COLLIDER_BOX, .size = {.29f, .175f, .19f}};
    } else if (strstr(bone, "Head")) {
        // Both fitted heads span y=1.311..1.701, centred at (0, 1.506,
        // .025). The Head bone is at y=1.345, below the skull centre.
        p.shape = (fw_shape_t){.type = FW_COLLIDER_SPHERE, .radius = .205f, .center = {0, .161f, .025f}};
        // The stylized skull should weigh about 5 kg, not the 27 kg
        // produced by the engine's default density at this size.
        p.density = 140;
        p.joint.axis = fw_vec3(0, 1, 0);
        p.joint.limits = fw_joint_range(-.9f, .9f);
        p.joint.limits.swing = true;
        p.joint.limits.cone = .6f;
        body_physics_resistance(&p, 12, 1.8f, 7);
    } else if (strstr(bone, "Chest") || strstr(bone, "Spine")) {
        bool chest = strstr(bone, "Chest") != NULL;
        p.shape = (fw_shape_t){.type = FW_COLLIDER_BOX,
                               .size = chest ? fw_vec3(.27f, .18f, .18f) : fw_vec3(.241f, .133f, .163f),
                               .center = {0, chest ? .09f : .067f, 0}};
        p.density = chest ? 1100 : 1600;
        p.joint.axis = fw_vec3(0, 1, 0);
        p.joint.limits = fw_joint_range(-.25f, .25f);
        p.joint.limits.swing = true;
        p.joint.limits.cone = chest ? .3f : .22f;
        body_physics_resistance(&p, chest ? 45 : 60, chest ? 5 : 6, chest ? 18 : 22);
    } else if (strstr(bone, "Hand") || strstr(bone, "Foot")) {
        bool foot = strstr(bone, "Foot") != NULL;
        p.shape = (fw_shape_t){.type = FW_COLLIDER_BOX,
                               .size = {.093f, .085f, foot ? .20f : .094f},
                               .center = {0, foot ? -.055f : 0, foot ? .05f : 0}};
        p.density = 900;
        p.joint.axis = foot ? fw_vec3(1, 0, 0) : fw_vec3(0, 1, 0);
        p.joint.limits = foot ? fw_joint_range(-.55f, .65f) : fw_joint_range(-.7f, .7f);
        p.joint.limits.swing = true;
        p.joint.limits.cone = foot ? .22f : .3f;
        body_physics_resistance(&p, foot ? 8 : 2.5f, foot ? 1.1f : .35f, foot ? 5 : 1.5f);
    } else if (strstr(bone, "Arm") || strstr(bone, "Leg")) {
        for (unsigned child = 0; child < count; child++) {
            if (fw_rig_parent(rig, child) == (int)k) {
                p.end = fw_rig_joint_name(rig, child);
                break;
            }
        }
        if (!p.end) {
            return false;
        }
        bool leg = strstr(bone, "Leg") != NULL;
        bool lower = strstr(bone, "Lower") != NULL;
        p.radius = leg ? (lower ? .062f : .078f) : (lower ? .045f : .055f);
        p.density = leg ? (lower ? 1100 : 1400) : (lower ? 1200 : 1400);
        if (lower) {
            p.joint.type = FW_JOINT_HINGE;
            p.joint.axis = leg ? fw_vec3(1, 0, 0) : fw_vec3(0, strstr(bone, "Right") ? -1 : 1, 0);
            // Knees and elbows bend in one plane, with almost no
            // backwards travel. A small bend is the relaxed target.
            p.joint.limits = fw_joint_range(-.025f, leg ? 2.45f : 2.55f);
            body_physics_resistance(&p, leg ? 7 : 3, leg ? 1.4f : .65f, leg ? 9 : 4);
            p.joint.drive.target = leg ? .12f : .25f;
        } else if (leg) {
            p.joint.axis = fw_vec3(0, -1, 0);
            body_physics_resistance(&p, 12, 2.5f, 16);
        } else {
            p.joint.axis = fw_vec3(strstr(bone, "Right") ? 1 : -1, 0, 0);
            p.joint.limits = fw_joint_range(-1.1f, 1.1f);
            p.joint.limits.swing = true;
            p.joint.limits.cone = 1.6f;
            body_physics_resistance(&p, 4, .9f, 5);
            // Frame Y points along +/-Z for the mirrored shoulders.
            // Rotate toward the side of the body, not the bind T-pose.
            p.joint.drive.swing_y = -1.35f;
        }
    } else {
        return false;
    }
    *out = p;
    return true;
}
