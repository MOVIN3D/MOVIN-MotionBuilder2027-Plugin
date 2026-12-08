# MOVIN MotionBuilder 2027 Plugin v3.4.0

Receive live motion from MOVIN Studio in Autodesk MotionBuilder 2027, on a skeleton the
plugin builds for you or on a character that is already in your scene.

## Requirements

- **Autodesk MotionBuilder 2027**, Windows 64-bit. Other MotionBuilder versions are not supported.
- **MOVIN Studio v3.4.0 or later**, which has **MotionBuilder** in its streaming platform list.

For Character streaming, load the same character model in Studio and MotionBuilder.

## Installation

1. Download **MOVIN-MotionBuilder2027-Plugin-v3.4.0.zip** from the
   [latest release](https://github.com/MOVIN3D/MOVIN-MotionBuilder2027-Plugin/releases/latest)
   and extract it.
2. Close MotionBuilder.
3. Copy `movin_live_2027.dll` into
   `C:\Program Files\Autodesk\MotionBuilder 2027\bin\x64\plugins`.
   Windows asks for administrator permission.
4. Start MotionBuilder. **MOVIN Live** now appears in the **Asset Browser** under
   **Templates > Devices**.

If you cannot write to `Program Files`, keep the DLL in a folder of your own, add that
folder to the plug-in paths under **Settings > Preferences > SDK**, and restart MotionBuilder.

To update, close MotionBuilder, replace the DLL with the new one and start MotionBuilder
again. MotionBuilder loads plugins only when it starts.

## Quick Start

### 1. Add the device

1. Drag **MOVIN Live** from **Asset Browser > Templates > Devices** into the Viewer.
2. Select it in the **Navigator** under **Devices** to open its settings.
3. Leave **UDP port** at **11238**, or type another free port.
4. Tick **Online**. The box turns green and the device reports
   `Listening on UDP port 11238`.

### 2. Start streaming from Studio

1. In MOVIN Studio's streaming settings, select **MotionBuilder** as the platform.
2. Choose what to send: the **Actor**, or a **Character** loaded in Studio.
3. Set the destination to the MotionBuilder computer's IPv4 address, or `127.0.0.1` when
   both apps run on the same computer. Use the same port as the device.
4. Click **Start Streaming**. The device's status text changes from
   `Waiting for MOVIN Studio` to the streamed name, bone count and frame number.

Enable **Hand** in Studio to send finger motion as well.

### 3. Put the motion on a skeleton

Pick the step that matches what you are streaming.

**Actor: let the plugin build the skeleton**

1. In the device settings, open **Model Binding** and choose **Create...**.
2. A skeleton named `MOVIN:Reference` appears and follows the performer while **Live**
   is ticked.

**Character: drive the character in your scene**

1. Open the same `.fbx` you loaded in Studio with **File > Open**, or **File > Merge** to
   keep the device that is already in the scene.
2. Set **Hips bone** to the name of the character's pelvis bone, for example `Hips` or
   `mixamorig:Hips`.
3. In the Navigator or Viewer, select the top node of the character's skeleton.
4. Click **Drive Selected Skeleton**. The status text shows how many bones are driven.
5. Click **Release Scene Skeleton** to hand the skeleton back; it returns to the pose it
   had before.

Bones are matched by name, so a namespace added on either side does not matter.

## Record a Take

1. Tick **Recording** in the device settings.
2. Press **Record** in the Transport Controls, then **Play**.
3. Press **Stop** when the performance ends. The motion is now keyed in the current take.
4. Untick **Live** to play the take back instead of the incoming stream.

A driven scene character gets rotation keys on every bone and translation keys on the
hips only.

## Retarget an Actor to Another Character

1. Stream the **Actor** and create the skeleton with **Model Binding > Create...**.
2. Click **Characterize**. The plugin makes a HumanIK character from that skeleton, using
   its rest pose, and names it after the streamed Actor.
3. Select your own characterized character, open **Character Controls**, and set its
   **Source** to the character the plugin made.

Characterize works on the skeleton the plugin builds. If you are driving a scene skeleton,
click **Release Scene Skeleton** first.

## Streaming Status

While streaming, Studio's streaming panel shows what MotionBuilder is doing:

- **Target**: the skeleton being moved, `MOVIN:Reference` or the node you selected.
- **Match**: how many streamed bones were found on that skeleton, and how many are missing.
- **FPS**: **Motion** is what MotionBuilder receives; **Applied** is what reaches a skeleton
  while the device is **Live**.

Target and Match stay empty until a skeleton is bound in step 3 above.

When Studio and MotionBuilder run on separate computers, allow **UDP 11238** (or your
chosen port) into MotionBuilder and status replies on **UDP 39581** into Studio.

## Troubleshooting

| Problem | Check |
|---|---|
| MOVIN Live is not in the Asset Browser | Confirm the DLL is in the `plugins` folder of MotionBuilder **2027** and restart MotionBuilder. |
| `Could not listen on UDP port` | Another receiver is using the port. Stop it, or choose a free port in both apps. |
| Status stays at `Waiting for MOVIN Studio` | Check that Studio's platform is MotionBuilder, the destination IP and port are right, and the firewall allows the port. |
| The skeleton does not move | Tick **Online** and **Live**, and bind a skeleton with **Model Binding > Create...** or **Drive Selected Skeleton**. |
| Studio shows missing bones | Load the same character model on both sides and select the top node of its skeleton. |
| The character stays in place or the hips are wrong | Set **Hips bone** to the pelvis bone's name and click **Drive Selected Skeleton** again. |
| The scene character is not driven after reopening a scene | The port and Hips bone are saved with the scene, the link to the skeleton is not. Select the skeleton and click **Drive Selected Skeleton** again. |
| An `.fbx` does not open | Move the file to a folder whose path uses only English letters and open it from there. |

## Build from Source

The release DLL is all you need to use the plugin. To build it yourself you need
Visual Studio 2022 with C++, CMake 3.20 or later and MotionBuilder 2027.

```powershell
cmake -S . -B _build -G "Visual Studio 17 2022" -A x64
cmake --build _build --config Release
```

The plugin is written to `_build\Release\movin_live_2027.dll`. Pass
`-DMOBU_ROOT="<folder>"` to the first command if MotionBuilder 2027 is not installed in
its default folder.

## License

Copyright 2026 MOVIN. Licensed under the [Apache License 2.0](LICENSE).
