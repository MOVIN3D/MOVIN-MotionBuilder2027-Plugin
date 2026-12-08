#include "plugin/layout.h"

#include <cstdlib>
#include <string>

FBDeviceLayoutImplementation(movin_layout);
FBRegisterDeviceLayout(movin_layout, "movin_device", FB_DEFAULT_SDK_ICON);

bool movin_layout::FBCreate() {
    device = (movin_device*)(FBDevice*)Device;

    auto space = 8;
    auto height = 22;
    AddRegion("port_label", "port_label",
        space, kFBAttachLeft, "", 1.0,
        space, kFBAttachTop, "", 1.0,
        70, kFBAttachNone, nullptr, 1.0,
        height, kFBAttachNone, nullptr, 1.0);
    AddRegion("port_edit", "port_edit",
        space, kFBAttachRight, "port_label", 1.0,
        0, kFBAttachTop, "port_label", 1.0,
        80, kFBAttachNone, nullptr, 1.0,
        height, kFBAttachNone, nullptr, 1.0);
    AddRegion("hips_label", "hips_label",
        space, kFBAttachLeft, "", 1.0,
        space, kFBAttachBottom, "port_label", 1.0,
        70, kFBAttachNone, nullptr, 1.0,
        height, kFBAttachNone, nullptr, 1.0);
    AddRegion("hips_edit", "hips_edit",
        space, kFBAttachRight, "hips_label", 1.0,
        0, kFBAttachTop, "hips_label", 1.0,
        160, kFBAttachNone, nullptr, 1.0,
        height, kFBAttachNone, nullptr, 1.0);
    AddRegion("status_label", "status_label",
        space, kFBAttachLeft, "", 1.0,
        space, kFBAttachBottom, "hips_label", 1.0,
        -space, kFBAttachRight, "", 1.0,
        height * 4, kFBAttachNone, nullptr, 1.0);
    AddRegion("characterize_button", "characterize_button",
        space, kFBAttachLeft, "", 1.0,
        space, kFBAttachBottom, "status_label", 1.0,
        120, kFBAttachNone, nullptr, 1.0,
        height, kFBAttachNone, nullptr, 1.0);
    AddRegion("drive_button", "drive_button",
        space, kFBAttachRight, "characterize_button", 1.0,
        0, kFBAttachTop, "characterize_button", 1.0,
        170, kFBAttachNone, nullptr, 1.0,
        height, kFBAttachNone, nullptr, 1.0);
    SetControl("hips_label", hips_label);
    SetControl("hips_edit", hips_edit);
    SetControl("drive_button", drive_button);
    SetControl("characterize_button", characterize_button);
    SetControl("port_label", port_label);
    SetControl("port_edit", port_edit);
    SetControl("status_label", status_label);

    port_label.Caption = "UDP port :";
    port_edit.Text = std::to_string(static_cast<int>(device->Port)).c_str();
    port_edit.OnChange.Add(this, (FBCallback)&movin_layout::on_port_change);
    hips_label.Caption = "Hips bone :";
    hips_edit.Text = device->HipsBone.AsString();
    hips_edit.OnChange.Add(this, (FBCallback)&movin_layout::on_hips_change);
    status_label.WordWrap = true;
    characterize_button.Caption = "Characterize";
    characterize_button.OnClick.Add(this, (FBCallback)&movin_layout::on_characterize);
    drive_button.OnClick.Add(this, (FBCallback)&movin_layout::on_drive);

    FBSystem::TheOne().OnUIIdle.Add(this, (FBCallback)&movin_layout::on_idle);
    return true;
}

void movin_layout::FBDestroy() {
    FBSystem::TheOne().OnUIIdle.Remove(this, (FBCallback)&movin_layout::on_idle);
}

void movin_layout::on_port_change(HISender, HKEvent) {
    // Typed by the user: anything that is not a usable port leaves the device's port alone.
    auto port = std::atoi(port_edit.Text.AsString());
    if (port >= 1 && port <= 65535) {
        device->Port = port;
    }
    port_edit.Text = std::to_string(static_cast<int>(device->Port)).c_str();
}

void movin_layout::on_hips_change(HISender, HKEvent) {
    device->HipsBone = hips_edit.Text.AsString();
    device->rebind();
}

void movin_layout::on_characterize(HISender, HKEvent) {
    device->characterize();
}

// One button, reading as whichever of the two applies.
void movin_layout::on_drive(HISender, HKEvent) {
    if (device->report().target.empty()) {
        device->drive_selection();
    }
    else {
        device->release();
    }
}

void movin_layout::on_idle(HISender, HKEvent) {
    auto s = device->report();
    std::string text = s.frame < 0
        ? "Waiting for MOVIN Studio. Select MotionBuilder in Studio and stream to this port."
        : "Actor: " + s.actor + "\nBones: " + std::to_string(s.bones) + "\nFrame: " + std::to_string(s.frame);
    if (!s.target.empty()) {
        text += "\nDriving " + s.target + ": " + std::to_string(s.driven) + " of " + std::to_string(s.bones) + " bones";
    }
    if (!s.rejected.empty()) {
        text += "\nDropped a packet: " + s.rejected;
    }
    status_label.Caption = text.c_str();
    drive_button.Caption = s.target.empty() ? "Drive Selected Skeleton" : "Release Scene Skeleton";
}
