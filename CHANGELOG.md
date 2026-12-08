# Changelog

## 3.3.2 — 2026-12-08

First release. Requires MotionBuilder 2027 on Windows and MOVIN Studio v3.3.2 or later.

- Add the **MOVIN Live** device, which receives MOVIN Studio's MotionBuilder stream on
  UDP port 11238.
- Build a skeleton from an Actor stream with **Model Binding > Create...**, and turn it
  into a HumanIK character with **Characterize** for retargeting.
- Drive a character that is already in the scene with **Drive Selected Skeleton**. Bones
  are matched by name regardless of namespace, and pre-rotation, post-rotation and every
  rotation order are respected.
- Record the stream into the current take.
- Reply to Studio's status requests with the driven skeleton, matched and missing bones,
  and received and applied FPS.
- Validate incoming packets and report a dropped packet in the device's status text.
