#pragma once

#include "plugin/device.h"

// The device's pane in the Navigator: the port to listen on and what is arriving.
class movin_layout : public FBDeviceLayout {
    FBDeviceLayoutDeclare(movin_layout, FBDeviceLayout);

public:
    bool FBCreate() override;
    void FBDestroy() override;

private:
    void on_port_change(HISender pSender, HKEvent pEvent);
    void on_hips_change(HISender pSender, HKEvent pEvent);
    void on_characterize(HISender pSender, HKEvent pEvent);
    void on_drive(HISender pSender, HKEvent pEvent);
    void on_idle(HISender pSender, HKEvent pEvent);

    movin_device* device = nullptr;
    FBLabel port_label;
    FBEdit port_edit;
    FBLabel hips_label;
    FBEdit hips_edit;
    FBLabel status_label;
    FBButton characterize_button;
    FBButton drive_button;
};
