// Vulkan renderer. Draws both eyes in a single pass (multiview) with 4x MSAA.
//
// It is handed a device and a set of 2-layer images and never talks to OpenXR,
// so it can also be run off-headset.
#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <vector>

#include "../core/math.h"
#include "../world/scene.h"
#include "draw_list.h"
#include "gpu.h"
#include "shadow_maps.h"
#include "smoke_renderer.h"
#include "visible.h"

namespace vern {

struct ShaderSet {
    ShaderCode worldVert, worldFrag, skyVert, skyFrag, objectVert, objectFrag, shadowVert, shadowFrag, puffVert, puffFrag, personVert, glassVert, glassFrag,
        depthVert, depthCopyVert, depthPersonVert, gearVert, gearFrag, depthLeafVert, depthLeafFrag, carVert, depthCarVert, paneFrag, letterVert, letterFrag;
    SmokeRenderer::Programs smoke;
};

// The shaders compiled into the app by CMake.
ShaderSet builtinShaders();

class Renderer {
public:
    // `targets` are the headset's colour images: 2 array layers, one per eye.
    bool init(const GraphicsDevice& gpu, VkFormat colorFormat, VkExtent2D size,
              const std::vector<VkImage>& targets, const ShaderSet& shaders, const SceneMesh& scene);

    // Records and submits one stereo frame into targets[targetIndex].
    // Draws into the top left `area` of it; zero means all of it.
    bool render(uint32_t targetIndex, const EyeView eyes[2], float timeSeconds, const DrawList& objects, VkExtent2D area = {});

    uint32_t trianglesDrawn() const { return trianglesDrawn_; }  // in the last frame, per eye

    // Safe to call at any time, including after a failed init().
    void shutdown();

private:
    static constexpr uint32_t kFramesInFlight = 2;
    static constexpr VkSampleCountFlagBits kSamples = VK_SAMPLE_COUNT_4_BIT;
    static constexpr VkFormat kDepthFormat = VK_FORMAT_D32_SFLOAT;
    static constexpr float kNearPlane = 0.05f;

    struct Frame {
        VkCommandBuffer commands = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        Buffer uniforms;
        void* mapped = nullptr;
        VkDescriptorSet descriptors = VK_NULL_HANDLE, scopeDescriptors = VK_NULL_HANDLE;
        int hour = -1;   // whose sky the descriptors point at
        Buffer scopeUniforms;
        void* scopeMapped = nullptr;
        Buffer moving;  // this frame's instances, then its contact shadows
        void* movingMapped = nullptr;
        Buffer metal;    // how far each point of each car's cage has moved
        void* metalMapped = nullptr;
        Buffer bones;    // of everybody in view
        void* bonesMapped = nullptr;
        uint32_t carVersion[DrawList::kMaxCars] = {};
        Buffer smoke, scopeSmoke;
        void* smokeMapped = nullptr;
        void* scopeSmokeMapped = nullptr;
    };
    struct ShapeRange {
        uint32_t firstIndex = 0, indexCount = 0;
        int32_t firstVertex = 0;
    };
    enum class Layout { None, World, Object, Shadow, Puff, Letter, Person, Glass, GearFine, GearProps, Leaves, CarFine, CarProps, Bent, Pane, Depth, DepthObject, DepthModel, DepthPerson, DepthLeaves, DepthBent, Count };
    // Something drawn several times over: where its triangles and its copies are.
    struct Copies { ModelRange range; uint32_t first, count; };
    // Trees and street furniture: models that never move, grouped by kind.
    struct Standing { uint32_t gear; Instance copy; Vec3 centre; float radius, reach, fine; };  // fine: decides how near is near

    bool createRenderPass(VkFormat colorFormat, bool forScope, VkRenderPass* out);
    bool createScope(VkFormat colorFormat);
    bool createFramebuffers(VkFormat colorFormat, const std::vector<VkImage>& targets);
    bool createCommands();
    bool createPictures();
    bool createFrames();
    void describe(Frame& f, int hour);
    bool createPipelines(const ShaderSet& shaders);
    bool createPipeline(const ShaderCode& vert, const ShaderCode* frag, Layout layout, VkPipeline* out);
    bool placeScenery(const SceneMesh& scene);
    bool uploadScene(const SceneMesh& scene);
    bool uploadModels();
    bool uploadVehicles();
    bool upload(const void* vertices, VkDeviceSize vertexBytes, const void* indices, VkDeviceSize indexBytes, Buffer* vertexBuffer, Buffer* indexBuffer);
    // Copies of every model that `seen` lets through, into this frame's instances.
    template <class Seen> void gather(const DrawList& objects, Instance* instances, uint32_t* used, uint32_t limit, int coarser, const Seen& seen, std::vector<Copies>* glass, std::vector<Copies>* gear) const;
    template <class Seen> void gatherScenery(const DrawList& objects, Instance* instances, uint32_t* used, uint32_t limit, const Seen& seen, std::vector<Copies>* gear) const;

    Gpu gpu_;
    VkExtent2D size_{};
    VkRenderPass renderPass_ = VK_NULL_HANDLE, shadowPass_ = VK_NULL_HANDLE;
    Image msaaColor_, depth_;
    std::vector<VkImageView> targetViews_;
    std::vector<VkFramebuffer> framebuffers_;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline pipelines_[int(Layout::Count)] = {};  // None is the sky
    VkPipeline pipeline(Layout l) const { return pipelines_[int(l)]; }
    VehicleFile vehicles_;
    ModelFile models_;
    GearFile gear_;
    PersonFile person_;
    std::vector<Standing> scenery_;
    Buffer modelVertices_, modelIndices_, personVertices_, personIndices_, gearVertices_, gearIndices_, sceneryCopies_, vehicleVertices_, vehicleIndices_, vehicleBends_;
    Image gearPictures_[2][3];  // fine or for props; colour, slope, and the rest
    // Photographs: what things are covered with, the sky, and what shiny things mirror.
    Image surfaceColor_, surfaceNormal_, sky_, around_, font_;
    std::vector<VkImageView> skyAt_, aroundAt_;  // one for each hour
    VkSampler repeat_ = VK_NULL_HANDLE, skySampler_ = VK_NULL_HANDLE, smooth_ = VK_NULL_HANDLE, compare_ = VK_NULL_HANDLE;
    ShadowMap near_, far_, moving_;
    int shadowHour_ = -1;
    SmokeRenderer smoke_;
    // The picture in a telescopic sight: drawn first, in a small pass of its own.
    static constexpr uint32_t kScopeSize = 640;
    Image scopeImage_;
    VkRenderPass scopePass_ = VK_NULL_HANDLE;
    VkFramebuffer scopeFramebuffer_ = VK_NULL_HANDLE;
    bool scopeReady_ = false;
    std::vector<Chunk> chunks_;
    std::vector<DrawRange> visible_, scoped_, shaded_;
    std::vector<Copies> glass_, gearCopies_[kGearKinds], gearCasters_[kGearKinds];
    uint32_t trianglesDrawn_ = 0;
    ShapeRange shapes_[size_t(Shape::Count)];
    Buffer vertices_, indices_;
    uint32_t indexCount_ = 0;
    Frame frames_[kFramesInFlight];
    uint32_t frameIndex_ = 0;
};

}  // namespace vern
