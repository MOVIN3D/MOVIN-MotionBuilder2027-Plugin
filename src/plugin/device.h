#pragma once

#include <fbsdk/fbsdk.h>

#include "core/assembler.h"
#include "core/pose.h"
#include "core/status.h"

#include <array>
#include <mutex>
#include <string>
#include <vector>

// Receives MOVIN Studio's /MOVIN/Frame stream and drives a skeleton with it: one it makes
// from the stream (Model Binding > Create), or one already in the scene, matched by name.
class movin_device : public FBDevice {
    FBDeviceDeclare(movin_device, FBDevice);

public:
    // What the layout shows about the stream.
    struct status {
        std::string actor;
        int bones = 0;
        int frame = -1;
        // Why the last dropped datagram was dropped; empty once a frame arrives.
        std::string rejected;
        // Top of the scene skeleton being driven and how many streamed bones it has a model
        // for; empty when the device drives a skeleton of its own.
        std::string target;
        int driven = 0;
    };

    bool FBCreate() override;
    void FBDestroy() override;
    bool DeviceOperation(kDeviceOperations pOperation) override;
    bool AnimationNodeNotify(FBAnimationNode* pAnimationNode, FBEvaluateInfo* pEvaluateInfo) override;
    void DeviceIONotify(kDeviceIOs pAction, FBDeviceNotifyInfo& pDeviceNotifyInfo) override;
    bool FbxStore(FBFbxObject* pFbxObject, kFbxObjectStore pStoreWhat) override;
    bool FbxRetrieve(FBFbxObject* pFbxObject, kFbxObjectStore pStoreWhat) override;

    status report();
    void characterize();
    // Drives the skeleton under the selected model instead of one made from the stream.
    void drive_selection();
    void release();
    // Rebuilds the channels on the next idle, as after a change of what is driven.
    void rebind();

    // UDP port to listen on. Applied when the device goes online.
    FBPropertyInt Port;
    // Streamed bone that carries the body through the room, named with or without its
    // namespace. On a scene skeleton it is the one bone whose position is driven; the others
    // keep their own offsets.
    FBPropertyString HipsBone;
    // Run characterize(), drive_selection() and release(); they let scripts do what the
    // layout's buttons do.
    FBPropertyAction Characterize;
    FBPropertyAction DriveSelection;
    FBPropertyAction Release;

private:
    // A bone as the skeleton sees it: where it hangs, not how it is posed.
    struct joint {
        int index;
        int parent;
        std::string name;

        bool operator==(const joint& other) const {
            return index == other.index && parent == other.parent && name == other.name;
        }
    };

    // Local translation in centimetres and local rotation in Euler degrees.
    struct pose {
        std::array<double, 3> translation;
        std::array<double, 3> rotation;
    };

    // How a streamed bone lands on the model it drives. As it stands it fits a model the
    // device made itself.
    struct fit {
        // What MotionBuilder turns the model by around its own rotation.
        movin::quat pre = {0, 0, 0, 1};
        movin::quat post = {0, 0, 0, 1};
        movin::turn_order order = movin::turn_order::xyz;
        // Undoes the scene parent's rotation, for a bone with no driven bone above it.
        movin::quat into = {0, 0, 0, 1};
        // Whether the model follows the bone's position in the sender's world, and what
        // brings that position under the scene parent.
        bool world = false;
        FBMatrix from_world;
    };

    // What the scene holds for a skeleton, read before the channels are rebuilt for it.
    struct scan {
        // The target and everything below it, parents first, and where in the list each
        // one's parent is (-1 for the target). Empty when no scene skeleton is the target.
        std::vector<FBModel*> under;
        std::vector<int> up;
        // By place in the skeleton: the scene model a joint drives, null where there is
        // none, and how the joint lands on it.
        std::vector<FBModel*> models;
        std::vector<fit> landing;
    };

    struct channel {
        // Which streamed bone it carries.
        std::size_t at;
        // Null where the scene model keeps its own offset.
        FBAnimationNode* translation;
        FBAnimationNode* rotation;
        FBModelTemplate* model;
    };

    bool start();
    bool stop();
    void receive(const std::uint8_t* data, std::size_t size, kULong address, unsigned short port, double now, const FBTime& time);
    void record(const FBTime& time);
    std::vector<pose> fitted(const std::vector<movin::bone>& bones);
    static void run_characterize(HIObject object, bool pressed);
    static void run_drive_selection(HIObject object, bool pressed);
    static void run_release(HIObject object, bool pressed);
    void on_idle(HISender pSender, HKEvent pEvent);
    void bind(const std::vector<joint>& skeleton, const std::vector<pose>& rest, const scan& scene);
    void unbind();

    FBTCPIP network;
    int socket = 0;
    // Status answers leave by a socket of their own: an answer to a port nobody listens on
    // makes Windows fail the next read on the socket it was sent from.
    int replies = 0;
    std::vector<std::uint8_t> datagram;
    movin::assembler stream;

    FBModelTemplate* root = nullptr;
    // Top of the scene skeleton to drive; not set while the device drives its own.
    HdlFBPlugTemplate<FBModel> target;

    // Guards everything below: the I/O thread writes the stream state, the evaluation
    // thread reads it, and the UI thread rebuilds the channels.
    std::mutex guard;
    status latest;
    // The newest frame: its bones as they arrived, their skeleton and rest pose, and the
    // pose fitted to the channels. The pose is only current while `streamed` is `bound`.
    std::vector<movin::bone> newest;
    std::vector<joint> streamed;
    std::vector<pose> rest;
    std::vector<pose> poses;
    // Skeleton the channels were built for, with how each joint is driven. A joint has a
    // channel unless the scene skeleton has no model for it.
    std::vector<joint> bound;
    std::vector<fit> fits;
    std::vector<bool> driven;
    std::vector<channel> channels;
    // Templates that carry no bone: they stand for the scene models between the target and
    // the driven ones, so that the template tree has the scene's shape.
    std::vector<FBModelTemplate*> scaffold;

    // What a status answer says. The I/O thread writes the answer and cannot ask the scene,
    // so the UI thread leaves here what the stream moves: the top model's name, empty while
    // there is none, how many bones the skeleton under it has, and whether the device is live.
    std::string moving;
    int moving_bones = 0;
    bool seen_live = false;
    // When frames arrived, and when one went on to the channels of a live device. Not when
    // MotionBuilder evaluated one: it was seen to go seconds without evaluating a live device.
    movin::rate received;
    movin::rate applied;
    // When and from where the last frame came, and when the last answer left.
    double heard = -1;
    std::uint64_t source = 0;
    double answered = 0;
};
