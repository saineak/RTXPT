
#pragma once

#include "nvrhi/nvrhi.h"
#include <memory>

#if defined(RTXPT_EXPORTS) 
#define RTXPT_API __declspec(dllexport) 
#else 
#define RTXPT_API __declspec(dllimport)
#endif

namespace rtxpt {

    class RtxApplication;
    class MeshEntity;
    class Mesh;
    class SkinnedMeshEntity;
    class Scene;

    struct RTXPT_API ColorF {
        float r = 0.f;
        float g = 0.f;
        float b = 0.f;
    };

    struct RTXPT_API Vector4F {
        float x = 0.f;
        float y = 0.f;
        float z = 0.f;
        float w = 0.f;
    };

    struct RTXPT_API Vector3F {
        float x = 0.f;
        float y = 0.f;
        float z = 0.f; 
    };

    struct RTXPT_API Vector2F {
        float x = 0.f;
        float y = 0.f; 
    };

    struct RTXPT_API Matrix4x4 {
        Matrix4x4() {}
        Matrix4x4(float* v) { memcpy(data, v, sizeof(float) * 16); }
        float data[4][4] = { 0.f };
    };

    enum class MaterialDomain : uint8_t {
        Opaque,
        AlphaTested,
        AlphaBlended,
        Transmissive,
        TransmissiveAlphaTested,
        TransmissiveAlphaBlended
    };

    class MaterialImpl;
    class RTXPT_API Material {
    public:
        struct RTXPT_API Parameters {
            MaterialDomain domain = MaterialDomain::Opaque;

            nvrhi::TextureHandle base_or_diffuse_texture; // metal-rough: base color; spec-gloss: diffuse color; .a = opacity (both modes)
            nvrhi::TextureHandle metal_rough_or_specular_texture; // metal-rough: ORM map; spec-gloss: specular color, .a = glossiness
            nvrhi::TextureHandle normal_texture;
            nvrhi::TextureHandle emissive_texture;
            nvrhi::TextureHandle occlusion_texture;
            nvrhi::TextureHandle transmission_texture; // see KHR_materials_transmission; undefined on specular-gloss materials
            nvrhi::TextureHandle opacity_texture; // for renderers that store opacity or alpha mask separately, overrides baseOrDiffuse.a

            ColorF base_or_diffuse_color = { 1.f,1.f,1.f }; // metal-rough: base color, spec-gloss: diffuse color (if no texture present)
            ColorF specular_color = { 0.f,0.f,0.f }; // spec-gloss: specular color
            ColorF emissive_color = { 0.f,0.f,0.f };

            float emissive_intensity = 1.f; // additional multiplier for emissiveColor
            float metalness = 0.f; // metal-rough only
            float roughness = 0.f; // both metal-rough and spec-gloss
            float opacity = 1.f; // for transparent materials; multiplied by diffuse.a if present
            float alpha_cutoff = 0.5f; // for alpha tested materials
            float transmission_factor = 0.f; // see KHR_materials_transmission; undefined on specular-gloss materials
            float normal_texture_scale = 1.f;
            float occlusion_strength = 1.f;

            // Toggle between two PBR models: metal-rough and specular-gloss.
            // See the comments on the other fields here.
            bool specular_gloss_model = false;

            // Toggles for the textures. Only effective if the corresponding texture is non-null.
            bool enable_base_or_diffuse_texture = true;
            bool enable_metal_rough_or_specular_texture = true;
            bool enable_normal_texture = true;
            bool enable_emissive_texture = true;
            bool enable_occlusion_texture = true;
            bool enable_transmission_texture = true;
            bool enable_opacity_texture = true;

            bool double_sided = false;

            // Useful when metalness and roughness are packed into a 2-channel texture for BC5 encoding.
            bool metalness_in_red_channel = false;
        };
         
        Material(const Parameters& p);
        ~Material();

        Parameters& GetParameters() { return parameters; }
        void UpdateParameters();

    private: 
        Parameters parameters;
        MaterialImpl* impl = nullptr;
        friend Mesh;
    };

    class MeshImpl;
    class RTXPT_API Mesh {
    public:

        struct RTXPT_API Vertex {
            Vector3F position;
            Vector3F normal;
            Vector2F texcoord1;
            Vector2F texcoord2;
            Vector4F tangent;
            uint16_t joint[4];
            Vector4F weight;
        };

        struct RTXPT_API Primitive {

            enum class Type : uint8_t {
                Triangles,
                Lines,
                LineStrip
            };

            std::shared_ptr<Material> material;
            Type type = Type::Triangles;

            std::vector<uint32_t> indices;
            std::vector<Vertex> vertices; 
        };

        struct RTXPT_API Joint {
            std::string name;
            Vector3F position;
            Vector4F rotation = { 1,0,0,0 };
            Vector3F scale = { 1,1,1 };
            Matrix4x4 inverse_bind_matrix;
            std::vector<std::shared_ptr<Joint>> children;
        };

        struct RTXPT_API Desc {
            std::shared_ptr<Joint> joint_root;
            std::vector<Primitive> primitives;
        };

        Mesh();
        Mesh(const Desc& desc);
        ~Mesh();

        Desc& GetDesc() { return desc; }

    private:
        Desc desc;
		MeshImpl* impl = nullptr;
        friend MeshEntity;
        friend SkinnedMeshEntity;
	};

    class EntityImpl;
    class RTXPT_API Entity {
    public:
        Entity();
        virtual ~Entity();

        void SetPosition(const Vector3F& value);
        void SetRotation(const Vector4F& value);
        void SetScale(const Vector3F& value);

        void SetMatrix(const Matrix4x4& value);
        void SetUseMatrix(bool v);

	protected:

		EntityImpl* impl = nullptr;
        friend Scene;
    };

    class RTXPT_API LightEntity : public Entity {
    public:
        LightEntity();
        virtual ~LightEntity();

        void SetColor(ColorF color);
        void SetDirection(const Vector3F& direction);
    };

    class RTXPT_API DirectionalLightEntity : public LightEntity {
    public:
        DirectionalLightEntity();
        virtual ~DirectionalLightEntity();

        void SetIrradiance(float irradiance); 
        void SetAngularSize(float angularSize);

    };

    class RTXPT_API PointLightEntity : public LightEntity {
    public:
        PointLightEntity();
        virtual ~PointLightEntity();

        void SetIntensity(float intensity);
        void SetRadius(float radius);
    };

    class RTXPT_API SpotLightEntity : public LightEntity {
    public:
        SpotLightEntity();
        virtual ~SpotLightEntity();

        void SetIntensity(float intensity);
        void SetRadius(float radius);
        void SetInnerAngle(float innerAngle);
        void SetOuterAngle(float outerAngle);
    };

    class RTXPT_API MeshEntity : public Entity {
    public:
        MeshEntity(std::shared_ptr<Mesh> mesh);
		virtual ~MeshEntity();

    private:

        std::shared_ptr<Mesh> mesh;  
    };

    class JointInstanceImpl;
    class RTXPT_API JointInstance {
    public:
        JointInstance();
        ~JointInstance();

        void SetPosition(const Vector3F& value);
        void SetRotation(const Vector4F& value);
        void SetScale(const Vector3F& value);

        void SetMatrix(const Matrix4x4& value);
        void SetUseMatrix(bool v);

        std::vector<std::shared_ptr<JointInstance>> children;

    private:
        JointInstanceImpl* impl = nullptr;
        friend JointInstanceImpl;
        friend SkinnedMeshEntity;
    };

    class RTXPT_API SkinnedMeshEntity : public Entity {
    public:
        SkinnedMeshEntity(std::shared_ptr<Mesh> mesh);
        virtual ~SkinnedMeshEntity();

        std::shared_ptr<JointInstance> GetJointTree() { return joint_root; }
 
    private:
        std::shared_ptr<JointInstance> joint_root;
        std::shared_ptr<Mesh> mesh;
    };

    class RTXPT_API Scene {
    public:
        Scene();
 
        void AddEntity(std::shared_ptr<Entity> entity);
        void RemoveEntity(std::shared_ptr<Entity> entity); 
        void Refresh();
    };

    class RTXPT_API Renderer {
    public: 
        Vector3F GetCameraPosition();

        void SetCustormProjMatrix(const Matrix4x4& value, bool enabled = true);
        void SetCustormViewMatrix(const Matrix4x4& value, bool enabled = true);

        struct RTXPT_API _EnvironmentMap {
            void SetTexture(nvrhi::TextureHandle value);
            void SetTintColor(ColorF value);
            void SetIntensity(float value);
            void SetRotation(float roll, float pitch, float yaw);
            void Enabled(bool enabled);  
        } EnvironmentMap;

        void SetCameraPosition(Vector3F value); 
        void SetCameraRotation(float roll, float pitch, float yaw);
        void SetCameraFixRotation(float roll, float pitch, float yaw);
        void SetCameraFOV(float value);

        void SetFramebuffer(nvrhi::IFramebuffer* framebuffer);
        void Render();

    };

	class RtxApplicationImpl;
	class RTXPT_API RtxApplication {
	public:
		RtxApplication();
		~RtxApplication();

		void SetExecutablePath(const char* path);

        void Streamline_InitializePreDevice();
        void Streamline_InitializeDeviceDX(nvrhi::IDevice* device);

		int Init(std::string scene);
		
		void UpdateWindowInfo(float dpi, bool visible, bool focus);
		void KeyboardUpdate(int key, int scancode, int action, int mods);
		void KeyboardCharInput(unsigned int unicode, int mods);
		void MousePosUpdate(double xpos, double ypos);
		void MouseButtonUpdate(int button, int action, int mods);
		void MouseScrollUpdate(double xoffset, double yoffset);
        
		void BeginTick();
		void EndTick();

		bool IsShouldExit();
 
        Renderer* GetRenderer();
        Scene* GetScene();

        nvrhi::IDevice* GetDevice();

        static RtxApplication* Instance;

    private:

		RtxApplicationImpl* impl = nullptr;

        friend Material;
        friend Scene;
        friend Renderer;
	};

}
