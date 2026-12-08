#include "plugin/device.h"

#include "core/convert.h"
#include "core/pose.h"

#include <algorithm>
#include <chrono>
#include <limits>

FBDeviceImplementation(movin_device);
FBRegisterDevice("movin_device", movin_device, "MOVIN Live", "Receives motion from MOVIN Studio", "devices_body.svg");

namespace {
    constexpr int default_port = 11238;
    constexpr int sample_rate = 60;
    constexpr int largest_datagram = 65536;
    // Animation node ids of the channels start here, as in the SDK's skeleton device.
    constexpr int first_reference = 10000;
    const char* prefix = "MOVIN";

    movin::quat narrow(const FBQuaternion& q) {
        return {static_cast<float>(q[0]), static_cast<float>(q[1]), static_cast<float>(q[2]), static_cast<float>(q[3])};
    }

    movin::turn_order order_of(FBModelRotationOrder model) {
        // Also what a spheric order is read as; it has no Euler equivalent.
        auto order = movin::turn_order::xyz;
        switch (model) {
            case kFBEulerXZY:
                order = movin::turn_order::xzy;
                break;
            case kFBEulerYZX:
                order = movin::turn_order::yzx;
                break;
            case kFBEulerYXZ:
                order = movin::turn_order::yxz;
                break;
            case kFBEulerZXY:
                order = movin::turn_order::zxy;
                break;
            case kFBEulerZYX:
                order = movin::turn_order::zyx;
                break;
            default:
                break;
        }
        return order;
    }
}

bool movin_device::FBCreate() {
    root = new FBModelTemplate(prefix, "Reference", kFBModelTemplateRoot);
    ModelTemplate.Children.Add(root);

    SamplingMode = kFBHardwareTimestamp;
    SamplingPeriod = FBTime(0, 0, 1) / sample_rate;

    FBPropertyPublish(this, Port, "Port", nullptr, nullptr);
    Port = default_port;
    FBPropertyPublish(this, HipsBone, "HipsBone", nullptr, nullptr);
    HipsBone = "Hips";
    FBPropertyPublish(this, Characterize, "Characterize", nullptr, run_characterize);
    FBPropertyPublish(this, DriveSelection, "DriveSelection", nullptr, run_drive_selection);
    FBPropertyPublish(this, Release, "Release", nullptr, run_release);

    datagram.resize(largest_datagram);
    FBSystem::TheOne().OnUIIdle.Add(this, (FBCallback)&movin_device::on_idle);
    return true;
}

void movin_device::FBDestroy() {
    FBSystem::TheOne().OnUIIdle.Remove(this, (FBCallback)&movin_device::on_idle);
    ParentClass::FBDestroy();
}

// Returns whether the device is online afterwards.
bool movin_device::DeviceOperation(kDeviceOperations pOperation) {
    auto online = false;
    switch (pOperation) {
        case kOpInit:
            online = true;
            break;
        case kOpStart:
            online = start();
            break;
        case kOpStop:
            online = stop();
            break;
        case kOpReset:
            stop();
            online = start();
            break;
        case kOpDone:
            unbind();
            break;
        default:
            online = ParentClass::DeviceOperation(pOperation);
            break;
    }
    return online;
}

bool movin_device::start() {
    auto port = static_cast<int>(Port);
    auto listening = network.CreateSocket(socket, kFBTCPIP_DGRAM) && network.Bind(socket, 0 /* any address */, port)
        && network.CreateSocket(replies, kFBTCPIP_DGRAM);
    if (listening) {
        Information = ("Listening on UDP port " + std::to_string(port)).c_str();
    }
    else {
        stop();
        Information = ("Could not listen on UDP port " + std::to_string(port) + ". Another receiver may be using it.").c_str();
    }
    return listening;
}

bool movin_device::stop() {
    for (auto s : {&socket, &replies}) {
        if (*s != 0) {
            network.CloseSocket(*s);
            *s = 0;
        }
    }
    stream = {};
    Information = "Offline";
    return false;
}

void movin_device::DeviceIONotify(kDeviceIOs pAction, FBDeviceNotifyInfo& pDeviceNotifyInfo) {
    if ((pAction == kIOStopModeRead || pAction == kIOPlayModeRead) && socket != 0) {
        auto now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        auto size = 0;
        kULong address = 0;
        unsigned short port = 0;
        // The socket does not block; an empty read means the queue is drained.
        auto read = [&] {
            size = 0;
            network.ReadDatagram(socket, datagram.data(), largest_datagram, &size, &address, &port);
            return size > 0;
        };
        while (read()) {
            receive(datagram.data(), static_cast<std::size_t>(size), address, port, now, pDeviceNotifyInfo.GetLocalTime());
        }
    }
}

void movin_device::receive(const std::uint8_t* data, std::size_t size, kULong address, unsigned short port, double now, const FBTime& time) {
    auto sender = std::uint64_t{address} << 16 | port;
    try {
        movin::osc_reader reader(data, size);
        auto to = reader.text();
        if (to == movin::status_request_address) {
            // Answered here on the I/O thread, so that Studio still sees the device while
            // MotionBuilder's interface is busy.
            auto request = movin::read_status_request(reader);
            movin::status_reply reply;
            auto due = false;
            {
                std::lock_guard lock(guard);
                // At most four answers a second, whoever asks.
                due = now - answered >= 0.25;
                if (due) {
                    answered = now;
                    auto applying = !moving.empty() && streamed == bound;
                    reply.token = request.token;
                    reply.target = moving;
                    reply.bones = moving.empty() ? 0 : moving_bones;
                    reply.matched = applying ? static_cast<int>(channels.size()) : 0;
                    reply.missing = applying ? static_cast<int>(bound.size() - channels.size()) : 0;
                    reply.received = received.per_second(now);
                    reply.applied = applying ? applied.per_second(now) : 0;
                    reply.age = heard < 0 ? -1 : static_cast<float>(now - heard);
                    reply.same_source = heard >= 0 && source == sender;
                    reply.error = latest.rejected;
                }
            }
            if (due) {
                auto bytes = movin::write_status(reply);
                network.WriteDatagram(replies, bytes.data(), static_cast<int>(bytes.size()), nullptr, address, static_cast<unsigned short>(request.port));
            }
        }
        else if (to == movin::frame_address) {
            auto frame = stream.add(sender, movin::read_chunk(reader), now);
            if (frame) {
                movin::to_mobu(*frame);
                std::vector<joint> skeleton;
                std::vector<pose> resting;
                for (auto& b : frame->bones) {
                    skeleton.push_back({b.index, b.parent, b.name});
                    resting.push_back({{b.position.x, b.position.y, b.position.z}, movin::euler(b.rest, movin::turn_order::xyz)});
                }
                {
                    std::lock_guard lock(guard);
                    latest = {frame->actor, static_cast<int>(frame->bones.size()), frame->index, ""};
                    streamed = std::move(skeleton);
                    rest = std::move(resting);
                    newest = std::move(frame->bones);
                    received.add(now);
                    heard = now;
                    source = sender;
                    // Until the channels are rebuilt for a new skeleton there is nothing to fit it to.
                    if (streamed == bound) {
                        poses = fitted(newest);
                        if (seen_live && !channels.empty()) {
                            applied.add(now);
                        }
                        if (FBPlayerControl::TheOne().GetTransportMode() == kFBTransportPlay) {
                            record(time);
                        }
                    }
                }
                AckOneSampleReceived();
            }
        }
    }
    catch (const movin::rejected& e) {
        {
            std::lock_guard lock(guard);
            latest.rejected = e.what();
        }
        AckOneBadSampleReceived();
    }
}

// The frame's pose as the driven models take it: each rotation under whatever the model
// itself hangs from and turns by, and a position in the sender's world brought under the
// model's parent.
std::vector<movin_device::pose> movin_device::fitted(const std::vector<movin::bone>& bones) {
    auto above = movin::parents(bones);
    auto turned = movin::turns(bones, above, driven);
    std::vector<pose> fit_to;
    for (std::size_t i = 0; i < bones.size(); i++) {
        auto& f = fits[i];
        auto& p = bones[i].position;
        std::array<double, 3> translation = {p.x, p.y, p.z};
        if (f.world) {
            auto world = movin::world_position(bones, above, i);
            FBVector4d local;
            FBVectorMatrixMult(local, f.from_world, FBVector4d(world.x, world.y, world.z, 1));
            translation = {local[0], local[1], local[2]};
        }
        fit_to.push_back({translation, movin::euler(movin::conjugate(f.pre) * f.into * turned[i] * f.post, f.order)});
    }
    return fit_to;
}

// Keys the newest pose into the take. A node has somewhere to record to only while the
// device is in record mode and the transport is recording.
void movin_device::record(const FBTime& time) {
    for (auto& c : channels) {
        auto translation = c.translation == nullptr ? nullptr : c.translation->GetAnimationToRecord();
        if (translation != nullptr) {
            translation->KeyAdd(time, poses[c.at].translation.data());
        }
        auto rotation = c.rotation->GetAnimationToRecord();
        if (rotation != nullptr) {
            rotation->KeyAdd(time, poses[c.at].rotation.data());
        }
    }
}

bool movin_device::AnimationNodeNotify(FBAnimationNode*, FBEvaluateInfo* pEvaluateInfo) {
    // The UI thread holds the lock while it rebuilds the channels; skip that cycle.
    std::unique_lock lock(guard, std::try_to_lock);
    if (lock.owns_lock() && !channels.empty() && streamed == bound) {
        for (auto& c : channels) {
            c.rotation->WriteData(poses[c.at].rotation.data(), pEvaluateInfo);
            if (c.translation != nullptr) {
                c.translation->WriteData(poses[c.at].translation.data(), pEvaluateInfo);
            }
        }
    }
    return true;
}

// Model templates can only change on the UI thread, so a new skeleton in the stream is
// picked up here.
void movin_device::on_idle(HISender, HKEvent) {
    std::vector<joint> skeleton;
    std::vector<pose> resting;
    // The device's own skeleton has models only once the user has made the model binding.
    FBModel* topmost = target.Ok() ? static_cast<FBModel*>(target) : static_cast<FBModel*>(root->Model);
    std::string topmost_name = topmost == nullptr ? "" : topmost->LongName.AsString();
    {
        std::lock_guard lock(guard);
        moving = topmost_name;
        seen_live = Live;
        if (streamed != bound) {
            skeleton = streamed;
            resting = rest;
        }
    }
    if (!skeleton.empty()) {
        // Read before the lock is taken: evaluating the scene comes back to this device.
        scan scene;
        scene.models.assign(skeleton.size(), nullptr);
        scene.landing.assign(skeleton.size(), fit{});
        if (target.Ok()) {
            FBSystem::TheOne().Scene->Evaluate();
            scene.under = {static_cast<FBModel*>(target)};
            scene.up = {-1};
            for (std::size_t i = 0; i < scene.under.size(); i++) {
                for (auto k = 0; k < scene.under[i]->Children.GetCount(); k++) {
                    scene.under.push_back(scene.under[i]->Children[k]);
                    scene.up.push_back(static_cast<int>(i));
                }
            }
            auto& models = scene.models;
            auto above = movin::parents(skeleton);
            std::string hips = HipsBone.AsString();
            auto turn = [](FBVector3d degrees) {
                FBQuaternion q;
                FBRotationToQuaternion(q, FBRVector(degrees[0], degrees[1], degrees[2]), kFBXYZ);
                return narrow(q);
            };
            for (std::size_t i = 0; i < skeleton.size(); i++) {
                auto& name = skeleton[i].name;
                // The scene may hold the skeleton under another namespace than the stream
                // names it with. A model goes to the first bone that asks for it.
                auto bare = name.substr(name.rfind(':') + 1);
                auto taken = models.begin() + i;
                auto found = std::find_if(scene.under.begin(), scene.under.end(), [&](FBModel* m) {
                    return bare == m->Name.AsString() && std::find(models.begin(), taken, m) == taken;
                });
                if (found != scene.under.end()) {
                    FBModel* model = *found;
                    FBModel* parent = model->Parent;
                    auto& f = scene.landing[i];
                    models[i] = model;
                    if (model->RotationActive) {
                        f.pre = turn(model->PreRotation);
                        f.post = turn(model->PostRotation);
                        f.order = order_of(model->RotationOrder);
                    }
                    auto top = true;
                    for (auto a = above[i]; a >= 0; a = above[a]) {
                        top = top && models[a] == nullptr;
                    }
                    if (top && parent != nullptr) {
                        FBMatrix turned;
                        FBQuaternion q;
                        parent->GetMatrix(turned, kModelRotation, true);
                        FBMatrixToQuaternion(q, turned);
                        f.into = movin::conjugate(narrow(q));
                    }
                    if (name == hips || bare == hips) {
                        // What is above the hips is taken to stay where it is now.
                        f.world = true;
                        if (parent != nullptr) {
                            FBMatrix placed;
                            parent->GetMatrix(placed, kModelTransformation, true);
                            FBMatrixInverse(f.from_world, placed);
                        }
                    }
                }
            }
        }

        // New animation nodes start neither live nor recording. The first skeleton goes
        // live, since streaming is what the device is for; a later one keeps the user's choice.
        auto live = channels.empty() || static_cast<bool>(Live);
        auto recording = !channels.empty() && static_cast<bool>(RecordMode);
        FBPlayerControl::TheOne().EvaluationPause();
        {
            std::lock_guard lock(guard);
            unbind();
            bind(skeleton, resting, scene);
            // The channels have no pose of their own until the next frame arrives.
            if (streamed == bound) {
                poses = fitted(newest);
            }
        }
        Live = live;
        RecordMode = recording;
        FBPlayerControl::TheOne().EvaluationResume();
    }
}

void movin_device::bind(const std::vector<joint>& skeleton, const std::vector<pose>& resting, const scan& scene) {
    auto carry = [&](std::size_t i, FBModelTemplate* model, bool placed) {
        auto reference = first_reference + static_cast<int>(i);
        auto& name = skeleton[i].name;
        channel c;
        c.at = i;
        c.translation = placed ? AnimationNodeOutCreate(reference, FBString(name.c_str(), " T"), ANIMATIONNODE_TYPE_LOCAL_TRANSLATION) : nullptr;
        c.rotation = AnimationNodeOutCreate(reference, FBString(name.c_str(), " R"), ANIMATIONNODE_TYPE_LOCAL_ROTATION);
        c.model = model;
        if (c.translation != nullptr) {
            model->Bindings.Add(c.translation);
        }
        model->Bindings.Add(c.rotation);
        channels.push_back(c);
    };

    auto& under = scene.under;
    if (under.empty()) {
        // A skeleton of the device's own: a template per joint, for Model Binding > Create.
        for (std::size_t i = 0; i < skeleton.size(); i++) {
            auto& j = skeleton[i];
            auto model = new FBModelTemplate(prefix, j.name.c_str(), kFBModelTemplateSkeleton);
            model->DefaultTranslation = FBVector3d(resting[i].translation[0], resting[i].translation[1], resting[i].translation[2]);
            model->DefaultRotation = FBVector3d(resting[i].rotation[0], resting[i].rotation[1], resting[i].rotation[2]);

            // A parent always comes before its children, so its channel already exists.
            auto parent = std::find_if(skeleton.begin(), skeleton.begin() + i, [&](const joint& p) { return p.index == j.parent; });
            (j.parent == -1 ? root : channels[parent - skeleton.begin()].model)->Children.Add(model);
            carry(i, model, true);
        }
    }
    else {
        // MotionBuilder binds templates to models that are already there by walking both
        // trees from the top and pairing children by name; a template it cannot pair gets a
        // new model. So the templates mirror the scene: one for every model that is driven
        // or leads to one, named as the model is and resting where the model is now.
        std::vector<std::size_t> carries;
        for (auto model : under) {
            carries.push_back(std::find(scene.models.begin(), scene.models.end(), model) - scene.models.begin());
        }
        std::vector<bool> needed(under.size(), false);
        for (auto k = under.size(); k-- > 0;) {
            needed[k] = needed[k] || carries[k] < skeleton.size();
            if (needed[k] && scene.up[k] >= 0) {
                needed[scene.up[k]] = true;
            }
        }
        if (needed[0]) {
            std::vector<FBModelTemplate*> made(under.size(), nullptr);
            ModelTemplate.Children.Remove(root);
            for (std::size_t k = 0; k < under.size(); k++) {
                if (needed[k]) {
                    FBModel* model = under[k];
                    std::string name = model->Name.AsString();
                    std::string full = model->LongName.AsString();
                    auto space = full.size() > name.size() ? full.substr(0, full.size() - name.size() - 1) : std::string();
                    made[k] = new FBModelTemplate(space.c_str(), name.c_str(), k == 0 ? kFBModelTemplateRoot : kFBModelTemplateSkeleton);
                    made[k]->DefaultTranslation = FBVector3d(model->Translation);
                    made[k]->DefaultRotation = FBVector3d(model->Rotation);
                    made[k]->DefaultScaling = FBVector3d(model->Scaling);
                    (k == 0 ? ModelTemplate.Children : made[scene.up[k]]->Children).Add(made[k]);
                    if (carries[k] < skeleton.size()) {
                        carry(carries[k], made[k], scene.landing[carries[k]].world);
                    }
                    else {
                        scaffold.push_back(made[k]);
                    }
                }
            }
            ModelBindingRoot = under[0];
        }
    }
    for (auto model : scene.models) {
        driven.push_back(under.empty() || model != nullptr);
    }
    // A rig may use other models than skeleton nodes for bones; those count where driven.
    moving_bones = under.empty() ? static_cast<int>(skeleton.size()) : static_cast<int>(std::count_if(under.begin(), under.end(), [&](FBModel* m) {
        return m->Is(FBModelSkeleton::TypeInfo) || std::find(scene.models.begin(), scene.models.end(), m) != scene.models.end();
    }));
    fits = scene.landing;
    bound = skeleton;
}

void movin_device::unbind() {
    auto templates = scaffold;
    for (auto& c : channels) {
        if (c.translation != nullptr) {
            c.model->Bindings.Remove(c.translation);
            AnimationNodeDestroy(c.translation);
        }
        c.model->Bindings.Remove(c.rotation);
        AnimationNodeDestroy(c.rotation);
        templates.push_back(c.model);
    }
    // Taken apart before anything is deleted, so that no template takes its children along.
    for (auto t : templates) {
        t->Children.RemoveAll();
    }
    root->Children.RemoveAll();
    if (ModelTemplate.Children.Find(root) < 0) {
        // A scene skeleton was bound: let go of it and put the device's own root back.
        ModelBindingRoot = static_cast<FBModel*>(nullptr);
        ModelTemplate.Children.RemoveAll();
        ModelTemplate.Children.Add(root);
    }
    for (auto t : templates) {
        delete t;
    }
    channels.clear();
    scaffold.clear();
    driven.clear();
    fits.clear();
    moving_bones = 0;
    bound.clear();
}

void movin_device::run_drive_selection(HIObject object, bool pressed) {
    if (pressed) {
        FBCast<movin_device>(object)->drive_selection();
    }
}

void movin_device::run_release(HIObject object, bool pressed) {
    if (pressed) {
        FBCast<movin_device>(object)->release();
    }
}

// For a character MOVIN Studio streams as its own bones: the same model is loaded here,
// and the bones under the selected model that carry a streamed bone's name are driven.
void movin_device::drive_selection() {
    FBModelList selected;
    FBGetSelectedModels(selected, nullptr, true, false);
    if (selected.GetCount() == 0) {
        FBMessageBox("MOVIN Live", "Select the top of the skeleton to drive, then try again.", "OK");
    }
    else {
        target = HdlFBPlugTemplate<FBModel>(selected[0]);
        rebind();
    }
}

void movin_device::release() {
    target = HdlFBPlugTemplate<FBModel>();
    rebind();
}

void movin_device::rebind() {
    std::lock_guard lock(guard);
    bound.clear();
}

void movin_device::run_characterize(HIObject object, bool pressed) {
    if (pressed) {
        FBCast<movin_device>(object)->characterize();
    }
}

// Makes a HumanIK character out of the bound skeleton, so the stream can drive any other
// character through MotionBuilder's retargeting. Bones are matched to HumanIK slots by
// name; MOVIN Studio's Actor skeleton already uses HumanIK's names (Hips, Spine1, LeftForeArm).
void movin_device::characterize() {
    std::vector<pose> stance;
    std::string name;
    {
        std::lock_guard lock(guard);
        if (streamed == bound) {
            stance = rest;
            name = latest.actor;
        }
    }
    FBModel* reference = root->Model;
    auto modelled = reference != nullptr && std::all_of(channels.begin(), channels.end(), [](const channel& c) {
        FBModel* model = c.model->Model;
        return model != nullptr;
    });
    if (stance.empty() || !modelled || target.Ok()) {
        FBMessageBox("MOVIN Live", "There is no skeleton to characterize yet.\n\nCharacterize works on the skeleton MOVIN Live makes: release any scene skeleton, start streaming from MOVIN Studio, then choose Model Binding > Create.", "OK");
    }
    else {
        // HumanIK reads the stance from the skeleton as it stands, so hold the rest pose
        // while it does.
        auto live = static_cast<bool>(Live);
        Live = false;
        for (std::size_t i = 0; i < channels.size(); i++) {
            FBModel* model = channels[i].model->Model;
            model->Translation = FBVector3d(stance[i].translation[0], stance[i].translation[1], stance[i].translation[2]);
            model->Rotation = FBVector3d(stance[i].rotation[0], stance[i].rotation[1], stance[i].rotation[2]);
        }
        FBSystem::TheOne().Scene->Evaluate();

        // The stream carries rest rotations but no rest position, and the actor may be
        // anywhere in the room: stand the stance on the floor over the reference.
        auto hips = std::find_if(bound.begin(), bound.end(), [](const joint& j) { return j.name == "Hips"; });
        if (hips != bound.end()) {
            auto place = [](FBModel* model) {
                FBVector3d at;
                model->GetVector(at, kModelTranslation, true);
                return at;
            };
            auto floor = place(reference);
            auto lowest = std::numeric_limits<double>::max();
            for (auto& c : channels) {
                lowest = std::min(lowest, place(c.model->Model)[1]);
            }
            FBModel* model = channels[hips - bound.begin()].model->Model;
            model->SetVector(FBVector3d(floor[0], place(model)[1] - lowest + floor[1], floor[2]), kModelTranslation, true);
            FBSystem::TheOne().Scene->Evaluate();
        }

        auto character = new FBCharacter(name.c_str());
        auto link = [&](FBModel* model) {
            auto slot = character->PropertyList.Find(FBString(model->Name.AsString(), "Link"), false);
            if (slot != nullptr && slot->IsList()) {
                static_cast<FBPropertyListComponent*>(slot)->Add(model);
            }
        };
        link(reference);
        for (auto& c : channels) {
            link(c.model->Model);
        }
        auto characterized = character->SetCharacterizeOn(true);
        std::string error = characterized ? "" : character->GetCharacterizeError();
        if (!characterized) {
            character->FBDelete();
        }
        Live = live;
        if (!characterized) {
            Information = ("Could not characterize: " + error).c_str();
            FBMessageBox("MOVIN Live", ("MotionBuilder could not characterize the skeleton.\n\n" + error).c_str(), "OK");
        }
    }
}

movin_device::status movin_device::report() {
    std::lock_guard lock(guard);
    auto s = latest;
    if (target.Ok()) {
        s.target = target->LongName.AsString();
        s.driven = static_cast<int>(channels.size());
    }
    return s;
}

bool movin_device::FbxStore(FBFbxObject* pFbxObject, kFbxObjectStore pStoreWhat) {
    if (pStoreWhat & kAttributes) {
        pFbxObject->FieldWriteI("Port", static_cast<int>(Port));
        pFbxObject->FieldWriteC("HipsBone", HipsBone.AsString());
    }
    return true;
}

bool movin_device::FbxRetrieve(FBFbxObject* pFbxObject, kFbxObjectStore pStoreWhat) {
    if (pStoreWhat & kAttributes) {
        Port = pFbxObject->FieldReadI("Port", default_port);
        HipsBone = pFbxObject->FieldReadC("HipsBone", "Hips");
    }
    return true;
}
