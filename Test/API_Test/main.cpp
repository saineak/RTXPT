#include "RtxptAPI.h"

using namespace rtxpt;

 
#include <Windows.h>
#include <d3d12.h> 
#include <dxgi1_5.h> 
#include <d3dcompiler.h>   
#include "nvrhi/d3d12.h"

#include <stb_image.h>
#include <cgltf.h>

nvrhi::DeviceHandle NV;
ID3D12Device* DX = nullptr;

bool initialize() {

    HMODULE m_dxgi_instance = LoadLibrary("Dxgi.dll");
    HMODULE m_d3d12_instance = LoadLibrary("d3d12.dll");
    HMODULE m_d3d12_compile_instance = LoadLibrary("D3DCompiler_47.dll");

    if (!m_d3d12_compile_instance) {
        printf("D3DCompiler_47.dll load failed!");
        return false;
    }

    typedef HRESULT(WINAPI* PFN_CREATE_DXGI_FACTORY2)(UINT Flags, REFIID riid, _COM_Outptr_ void** ppFactory);

    auto DX_Function_CreateDXGIFactory2 = (PFN_CREATE_DXGI_FACTORY2)GetProcAddress(m_dxgi_instance, "CreateDXGIFactory2");
    if (DX_Function_CreateDXGIFactory2 == nullptr) {
        printf("DX_Function_CreateDXGIFactory2 load failed!");
        return false;
    }

    auto DX_Function_D3D12CreateDevice = (PFN_D3D12_CREATE_DEVICE)GetProcAddress(m_d3d12_instance, "D3D12CreateDevice");
    if (DX_Function_D3D12CreateDevice == nullptr) {
        printf("DX_Function_D3D12CreateDevice load failed!");
        return false;
    }

    auto DX_Function_D3DCompile = (pD3DCompile)GetProcAddress(m_d3d12_compile_instance, "D3DCompile");
    if (DX_Function_D3DCompile == nullptr) {
        printf("DX_Function_D3DCompile load failed!");
        return false;
    }
     
    { 

        auto hr = (DX_Function_D3D12CreateDevice(NULL, D3D_FEATURE_LEVEL_12_1, IID_PPV_ARGS(&DX)));


        ID3D12CommandQueue* m_d3d12_graphics_queue;

        D3D12_COMMAND_QUEUE_DESC dx_queue_desc;
        ZeroMemory(&dx_queue_desc, sizeof(dx_queue_desc));
        dx_queue_desc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
        dx_queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        dx_queue_desc.NodeMask = 1;
        hr = DX->CreateCommandQueue(&dx_queue_desc, IID_PPV_ARGS(&m_d3d12_graphics_queue));

        m_d3d12_graphics_queue->SetName(L"Graphics Queue");

        nvrhi::d3d12::DeviceDesc device_desc;
        //device_desc.errorCB = &DefaultMessageCallback::GetInstance();
        device_desc.pDevice = DX;
        device_desc.pGraphicsCommandQueue = m_d3d12_graphics_queue;
        device_desc.pComputeCommandQueue = 0;
        device_desc.pCopyCommandQueue = 0;
        device_desc.aftermathEnabled = false;
        device_desc.logBufferLifetime = false;
        device_desc.enableHeapDirectlyIndexed = false;

        NV = nvrhi::d3d12::createDevice(device_desc);

        nvrhi::CommandListParameters cmd_desc;
        cmd_desc.queueType = nvrhi::CommandQueue::Graphics;
        nvrhi::CommandListHandle CMD = NV->createCommandList(cmd_desc);

        cmd_desc.queueType = nvrhi::CommandQueue::Graphics;
        nvrhi::CommandListHandle RES_CMD = NV->createCommandList(cmd_desc);


    }

    return true;
}


#include <unordered_map>
#include <cmath>

static std::pair<const uint8_t*, size_t> cgltf_buffer_iterator_(const cgltf_accessor* accessor, size_t defaultStride)
{
    // TODO: sparse accessor support
    const cgltf_buffer_view* view = accessor->buffer_view;
    const uint8_t* data = (uint8_t*)view->buffer->data + view->offset + accessor->offset;
    const size_t stride = view->stride ? view->stride : defaultStride;
    return std::make_pair(data, stride);
}

void glftCreateSkinTree(std::unordered_map<cgltf_node*, Matrix4x4>& inverse_bind_matrices, cgltf_node* src_node, std::shared_ptr<Mesh::Joint> dst_parent) {

    auto node = std::make_shared<Mesh::Joint>();

    node->name = src_node->name;

    if (src_node->has_matrix) {
        const float* m = src_node->matrix;
    }
    else {
        Vector3F translation = Vector3F(0, 0, 0);
        Vector4F rotation = Vector4F(0, 0, 0, 1);
        Vector3F scale = Vector3F(1, 1, 1);

        if (src_node->has_translation) {
            node->position =
                Vector3F(src_node->translation[0], src_node->translation[1], src_node->translation[2]);
        }
        if (src_node->has_rotation) {
            node->rotation =
                Vector4F(src_node->rotation[0], src_node->rotation[1], src_node->rotation[2], src_node->rotation[3]);
        }
        if (src_node->has_scale) {
            node->scale =
                Vector3F(src_node->scale[0], src_node->scale[1], src_node->scale[2]);
        }
    }

    node->inverse_bind_matrix = inverse_bind_matrices[src_node];

    dst_parent->children.push_back(node);

    for (size_t i = 0; i < src_node->children_count; i++)
    {
        glftCreateSkinTree(inverse_bind_matrices, src_node->children[i], node);
    }
     
}

std::shared_ptr<Mesh> loadgltf(std::string name) {
    Mesh::Desc desc;
 
    cgltf_options options = {};

    cgltf_data* objects = nullptr;
    cgltf_result res = cgltf_parse_file(&options, name.c_str(), &objects);
    if (res != cgltf_result_success) {
        return nullptr;
    }

    res = cgltf_load_buffers(&options, objects, name.c_str());
    if (res != cgltf_result_success) { 
        return nullptr;
    }

    if (res == cgltf_result_success)
    {
        std::unordered_map<const cgltf_material*, std::shared_ptr<Material>> materials;

        for (size_t mat_idx = 0; mat_idx < objects->materials_count; mat_idx++)
        {
            const cgltf_material& material = objects->materials[mat_idx];

            Material::Parameters matinfo;

            if (material.has_pbr_specular_glossiness)
            {
                matinfo.specular_gloss_model = true;
                //matinfo->baseOrDiffuseTexture = load_texture(material.pbr_specular_glossiness.diffuse_texture.texture, true);
                //matinfo->metalRoughOrSpecularTexture = load_texture(material.pbr_specular_glossiness.specular_glossiness_texture.texture, true);
                matinfo.base_or_diffuse_color.r = material.pbr_specular_glossiness.diffuse_factor[0];
                matinfo.base_or_diffuse_color.g = material.pbr_specular_glossiness.diffuse_factor[1];
                matinfo.base_or_diffuse_color.b = material.pbr_specular_glossiness.diffuse_factor[2];

                matinfo.specular_color.r = material.pbr_specular_glossiness.specular_factor[0];
                matinfo.specular_color.g = material.pbr_specular_glossiness.specular_factor[1];
                matinfo.specular_color.b = material.pbr_specular_glossiness.specular_factor[2];

                matinfo.roughness = 1.f - material.pbr_specular_glossiness.glossiness_factor;
                matinfo.opacity = material.pbr_specular_glossiness.diffuse_factor[3];
            }
            else if (material.has_pbr_metallic_roughness)
            {
                matinfo.specular_gloss_model = false;
                // matinfo->baseOrDiffuseTexture = load_texture(material.pbr_metallic_roughness.base_color_texture.texture, true);
                // matinfo->metalRoughOrSpecularTexture = load_texture(material.pbr_metallic_roughness.metallic_roughness_texture.texture, false);
                matinfo.base_or_diffuse_color.r = material.pbr_metallic_roughness.base_color_factor[0];
                matinfo.base_or_diffuse_color.g = material.pbr_metallic_roughness.base_color_factor[1];
                matinfo.base_or_diffuse_color.b = material.pbr_metallic_roughness.base_color_factor[2];


                matinfo.metalness = material.pbr_metallic_roughness.metallic_factor;
                matinfo.roughness = material.pbr_metallic_roughness.roughness_factor;
                matinfo.opacity = material.pbr_metallic_roughness.base_color_factor[3];
            }

            matinfo.emissive_color.r = material.emissive_factor[0];
            matinfo.emissive_color.g = material.emissive_factor[1];
            matinfo.emissive_color.b = material.emissive_factor[2];

            matinfo.emissive_intensity = std::max(matinfo.emissive_intensity, material.emissive_factor[0]);
            matinfo.emissive_intensity = std::max(matinfo.emissive_intensity, material.emissive_factor[1]);
            matinfo.emissive_intensity = std::max(matinfo.emissive_intensity, material.emissive_factor[2]);

            if (matinfo.emissive_intensity > 0.f) {
                matinfo.emissive_color.r /= matinfo.emissive_intensity;
                matinfo.emissive_color.g /= matinfo.emissive_intensity;
                matinfo.emissive_color.b /= matinfo.emissive_intensity;
            }
            else
                matinfo.emissive_intensity = 1.f;

            materials.emplace(&material, std::make_shared<Material>(matinfo));

        }

        
        for (size_t i = 0; i < objects->nodes_count; i++)
        {
            const cgltf_node& node = objects->nodes[i];

            if (node.mesh) {
                const cgltf_mesh& mesh = *node.mesh;

                for (size_t prim_idx = 0; prim_idx < mesh.primitives_count; prim_idx++)
                {
                    Mesh::Primitive mmprim;
                    const cgltf_primitive& prim = mesh.primitives[prim_idx];

                    if ((prim.type != cgltf_primitive_type_triangles &&
                        prim.type != cgltf_primitive_type_line_strip &&
                        prim.type != cgltf_primitive_type_lines) ||
                        prim.attributes_count == 0)
                    {
                        continue;
                    }

                    if (prim.indices)
                    {
                        assert(prim.indices->component_type == cgltf_component_type_r_32u ||
                            prim.indices->component_type == cgltf_component_type_r_16u ||
                            prim.indices->component_type == cgltf_component_type_r_8u);
                        assert(prim.indices->type == cgltf_type_scalar);
                    }

                    const cgltf_accessor* positions = nullptr;
                    const cgltf_accessor* normals = nullptr;
                    const cgltf_accessor* tangents = nullptr;
                    const cgltf_accessor* texcoords = nullptr;
                    const cgltf_accessor* joint_weights = nullptr;
                    const cgltf_accessor* joint_indices = nullptr;
                    const cgltf_accessor* radius = nullptr;

                    for (size_t attr_idx = 0; attr_idx < prim.attributes_count; attr_idx++)
                    {
                        const cgltf_attribute& attr = prim.attributes[attr_idx];

                        switch (attr.type)
                        {
                        case cgltf_attribute_type_position:
                            assert(attr.data->type == cgltf_type_vec3);
                            assert(attr.data->component_type == cgltf_component_type_r_32f);
                            positions = attr.data;
                            break;
                        case cgltf_attribute_type_normal:
                            assert(attr.data->type == cgltf_type_vec3);
                            assert(attr.data->component_type == cgltf_component_type_r_32f);
                            normals = attr.data;
                            break;
                        case cgltf_attribute_type_tangent:
                            assert(attr.data->type == cgltf_type_vec4);
                            assert(attr.data->component_type == cgltf_component_type_r_32f);
                            tangents = attr.data;
                            break;
                        case cgltf_attribute_type_texcoord:
                            assert(attr.data->type == cgltf_type_vec2);
                            assert(attr.data->component_type == cgltf_component_type_r_32f);
                            if (attr.index == 0)
                                texcoords = attr.data;
                            break;
                        case cgltf_attribute_type_joints:
                            assert(attr.data->type == cgltf_type_vec4);
                            assert(attr.data->component_type == cgltf_component_type_r_8u || attr.data->component_type == cgltf_component_type_r_16u);
                            joint_indices = attr.data;
                            break;
                        case cgltf_attribute_type_weights:
                            assert(attr.data->type == cgltf_type_vec4);
                            assert(attr.data->component_type == cgltf_component_type_r_8u || attr.data->component_type == cgltf_component_type_r_16u || attr.data->component_type == cgltf_component_type_r_32f);
                            joint_weights = attr.data;
                            break;
                        case cgltf_attribute_type_custom:
                            if (strncmp(attr.name, "_RADIUS", 7) == 0)
                            {
                                assert(attr.data->type == cgltf_type_scalar);
                                assert(attr.data->component_type == cgltf_component_type_r_32f);
                                radius = attr.data;
                            }
                            break;
                        default:
                            break;
                        }
                    }

                    assert(positions);

                    size_t indexCount = 0;

                    if (prim.indices)
                    {
                        indexCount = prim.indices->count;

                        // copy the indices
                        auto [indexSrc, indexStride] = cgltf_buffer_iterator_(prim.indices, 0);

                        switch (prim.indices->component_type)
                        {
                        case cgltf_component_type_r_8u:
                            if (!indexStride) indexStride = sizeof(uint8_t);
                            for (size_t i_idx = 0; i_idx < indexCount; i_idx++)
                            {
                                mmprim.indices.push_back(*(const uint8_t*)indexSrc);
                                indexSrc += indexStride;
                            }
                            break;
                        case cgltf_component_type_r_16u:
                            if (!indexStride) indexStride = sizeof(uint16_t);
                            for (size_t i_idx = 0; i_idx < indexCount; i_idx++)
                            {
                                uint16_t v = *(const uint16_t*)indexSrc;
                                mmprim.indices.push_back(v);
                                indexSrc += indexStride;
                            }
                            break;
                        case cgltf_component_type_r_32u:
                            if (!indexStride) indexStride = sizeof(uint32_t);
                            for (size_t i_idx = 0; i_idx < indexCount; i_idx++)
                            {
                                mmprim.indices.push_back(*(const uint32_t*)indexSrc);
                                indexSrc += indexStride;
                            }
                            break;
                        default:
                            assert(false);
                        }
                    }
                    else
                    {
                        indexCount = positions->count;

                        // generate the indices 
                        for (size_t i_idx = 0; i_idx < indexCount; i_idx++) {
                            mmprim.indices.push_back((uint32_t)i_idx);
                        }
                    }

                    // dm::box3 bounds = dm::box3::empty();


                    mmprim.vertices.resize(positions->count);

                    if (positions)
                    {
                        auto [positionSrc, positionStride] = cgltf_buffer_iterator_(positions, sizeof(float) * 3);

                        for (size_t v_idx = 0; v_idx < positions->count; v_idx++) {
                            mmprim.vertices[v_idx].position.x = ((const float*)positionSrc)[0];
                            mmprim.vertices[v_idx].position.y = ((const float*)positionSrc)[1];
                            mmprim.vertices[v_idx].position.z = ((const float*)positionSrc)[2];

                            positionSrc += positionStride;
                        }
                    }

                    //if (radius)
                    //{
                    //    auto [radiusSrc, radiusStride] = cgltf_buffer_iterator(radius, sizeof(float));
                    //    float* radiusDst = buffers->radiusData.data() + totalVertices;
                    //    for (size_t v_idx = 0; v_idx < radius->count; v_idx++)
                    //    {
                    //        *radiusDst = *(const float*)radiusSrc;

                    //        bounds |= *radiusDst;

                    //        radiusSrc += radiusStride;
                    //        ++radiusDst;
                    //    }
                    //}
                    //else
                    //{
                    //    buffers->radiusData.clear();
                    //}

                    if (normals)
                    {
                        assert(normals->count == positions->count);

                        auto [normalSrc, normalStride] = cgltf_buffer_iterator_(normals, sizeof(float) * 3);

                        for (size_t v_idx = 0; v_idx < normals->count; v_idx++)
                        {
                            mmprim.vertices[v_idx].normal.x = ((const float*)normalSrc)[0];
                            mmprim.vertices[v_idx].normal.y = ((const float*)normalSrc)[1];
                            mmprim.vertices[v_idx].normal.z = ((const float*)normalSrc)[2];

                            normalSrc += normalStride;
                        }
                    }

                    if (tangents)
                    {
                        assert(tangents->count == positions->count);

                        auto [tangentSrc, tangentStride] = cgltf_buffer_iterator_(tangents, sizeof(float) * 4);

                        for (size_t v_idx = 0; v_idx < tangents->count; v_idx++)
                        {
                            mmprim.vertices[v_idx].tangent.x = ((const float*)tangentSrc)[0];
                            mmprim.vertices[v_idx].tangent.y = ((const float*)tangentSrc)[1];
                            mmprim.vertices[v_idx].tangent.z = ((const float*)tangentSrc)[2];
                            mmprim.vertices[v_idx].tangent.w = ((const float*)tangentSrc)[3];

                            tangentSrc += tangentStride;
                        }
                    }

                    if (texcoords)
                    {
                        assert(texcoords->count == positions->count);

                        auto [texcoordSrc, texcoordStride] = cgltf_buffer_iterator_(texcoords, sizeof(float) * 2);
                        //float2* texcoordDst = buffers->texcoord1Data.data() + totalVertices;

                        for (size_t v_idx = 0; v_idx < texcoords->count; v_idx++)
                        {
                            mmprim.vertices[v_idx].texcoord1.x = ((const float*)texcoordSrc)[0];
                            mmprim.vertices[v_idx].texcoord1.y = ((const float*)texcoordSrc)[1];

                            texcoordSrc += texcoordStride;
                        }
                    }
                    else
                    {
                        for (size_t v_idx = 0; v_idx < positions->count; v_idx++)
                        {
                            mmprim.vertices[v_idx].texcoord1.x = 0;
                            mmprim.vertices[v_idx].texcoord1.y = 0;
                        }
                    }

                    if (joint_indices)
                    {
                        //minfo->isSkinPrototype = true;

                        assert(joint_indices->count == positions->count);

                        auto [jointSrc, jointStride] = cgltf_buffer_iterator_(joint_indices, 0);

                        if (joint_indices->component_type == cgltf_component_type_r_8u)
                        {
                            if (!jointStride) jointStride = sizeof(uint8_t) * 4;

                            for (size_t v_idx = 0; v_idx < joint_indices->count; v_idx++)
                            {
                                mmprim.vertices[v_idx].joint[0] = jointSrc[0];
                                mmprim.vertices[v_idx].joint[1] = jointSrc[1];
                                mmprim.vertices[v_idx].joint[2] = jointSrc[2];
                                mmprim.vertices[v_idx].joint[3] = jointSrc[3];

                                jointSrc += jointStride;
                            }
                        }
                        else
                        {
                            assert(joint_indices->component_type == cgltf_component_type_r_16u);

                            if (!jointStride) jointStride = sizeof(uint16_t) * 4;

                            for (size_t v_idx = 0; v_idx < joint_indices->count; v_idx++)
                            {
                                const uint16_t* jointSrcUshort = (const uint16_t*)jointSrc;

                                mmprim.vertices[v_idx].joint[0] = jointSrcUshort[0];
                                mmprim.vertices[v_idx].joint[1] = jointSrcUshort[1];
                                mmprim.vertices[v_idx].joint[2] = jointSrcUshort[2];
                                mmprim.vertices[v_idx].joint[3] = jointSrcUshort[3];

                                jointSrc += jointStride;
                            }
                        }
                    }

                    if (joint_weights)
                    {
                        //minfo->isSkinPrototype = true;

                        assert(joint_weights->count == positions->count);

                        auto [weightSrc, weightStride] = cgltf_buffer_iterator_(joint_weights, 0);
                        // float4* weightDst = buffers->weightData.data() + totalVertices;

                        if (joint_weights->component_type == cgltf_component_type_r_8u)
                        {
                            if (!weightStride) weightStride = sizeof(uint8_t) * 4;

                            for (size_t v_idx = 0; v_idx < joint_indices->count; v_idx++)
                            {
                                mmprim.vertices[v_idx].weight =
                                    Vector4F(
                                        float(weightSrc[0]) / 255.f,
                                        float(weightSrc[1]) / 255.f,
                                        float(weightSrc[2]) / 255.f,
                                        float(weightSrc[3]) / 255.f
                                    );

                                weightSrc += weightStride;
                            }
                        }
                        else if (joint_weights->component_type == cgltf_component_type_r_16u)
                        {
                            if (!weightStride) weightStride = sizeof(uint16_t) * 4;
                             
                            for (size_t v_idx = 0; v_idx < joint_indices->count; v_idx++)
                            {
                                const uint16_t* weightSrcUshort = (const uint16_t*)weightSrc;

                                mmprim.vertices[v_idx].weight =
                                    Vector4F(
                                        float(weightSrcUshort[0]) / 65535.f,
                                        float(weightSrcUshort[1]) / 65535.f,
                                        float(weightSrcUshort[2]) / 65535.f,
                                        float(weightSrcUshort[3]) / 65535.f
                                    );

                                weightSrc += weightStride;
                            }
                        }
                        else
                        {
                            assert(joint_weights->component_type == cgltf_component_type_r_32f);

                            if (!weightStride) weightStride = sizeof(float) * 4;
                             
                            for (size_t v_idx = 0; v_idx < joint_indices->count; v_idx++) {
                                const float* weight = (const float*)weightSrc;

                                mmprim.vertices[v_idx].weight =
                                    Vector4F(
                                        weight[0],
                                        weight[1],
                                        weight[2],
                                        weight[3]
                                    );

                                weightSrc += weightStride;
                            }
                        }
                    }

                    if (prim.material)
                    {
                        mmprim.material = materials[prim.material];
                    }


                    desc.primitives.push_back(mmprim);

                }

                if (node.skin) {
                    const cgltf_skin& skin = *node.skin;

                    if (!skin.joints_count) continue;
 
                    std::unordered_map<cgltf_node*, Matrix4x4> inverse_bind_matrices;

                    if (skin.inverse_bind_matrices) {
                        cgltf_accessor* ibmAccessor = skin.inverse_bind_matrices;
                        assert(ibmAccessor->type == cgltf_type_mat4);
                        assert(ibmAccessor->component_type == cgltf_component_type_r_32f);

                        auto [ibmSrc, ibmStride] = cgltf_buffer_iterator_(ibmAccessor, sizeof(float) * 16);
                         
                        for (size_t i = 0; i < skin.joints_count; i++) {
                            const float* matrixData = (const float*)ibmSrc;

                            float mat[4][4] = {
                                { matrixData[0], matrixData[1], matrixData[2], matrixData[3]  },
                                { matrixData[4], matrixData[5], matrixData[6], matrixData[7]  },
                                { matrixData[8], matrixData[9], matrixData[10], matrixData[11] },
                                { matrixData[12], matrixData[13], matrixData[14], matrixData[15] }
                            };

                            inverse_bind_matrices.emplace(skin.joints[i], Matrix4x4(&mat[0][0]));

                            ibmSrc += ibmStride;
                        }
                    }
                    else {
                        float mat[4][4] = {
                            { 1,0,0,0 },
                            { 0,1,0,0 },
                            { 0,0,1,0 },
                            { 0,0,0,1 }
                        };

                        // 如果没有提供逆绑定矩阵，使用单位矩阵
                        for (size_t i = 0; i < skin.joints_count; i++) { 
                            inverse_bind_matrices.emplace(skin.joints[i], Matrix4x4(&mat[0][0]));
                        } 
                    }

                    desc.joint_root = std::make_shared<Mesh::Joint>();
                    desc.joint_root->name = "root";
                    glftCreateSkinTree(inverse_bind_matrices, skin.joints[0], desc.joint_root);

                    //struct StackItem {
                    //    std::shared_ptr<Mesh::Joint> dstParent;
                    //    cgltf_node** srcNodes = nullptr;
                    //    size_t srcCount = 0;
                    //};

                    //StackItem context;

                    //desc.joint_root = std::make_shared<Mesh::Joint>();
                    //desc.joint_root->inverse_bind_matrix = inverse_bind_matrices[skin.joints[0]];

                    //context.dstParent = desc.joint_root;
                    //context.srcNodes = skin.joints;
                    //context.srcCount = skin.joints_count;

                    //std::vector<StackItem> stack;

                    //while (context.srcCount > 0)
                    //{
                    //    cgltf_node* src = *context.srcNodes;
                    //    ++context.srcNodes;
                    //    --context.srcCount;

                    //    std::shared_ptr<Mesh::Joint> dst = std::make_shared<Mesh::Joint>();
                    //    dst->inverse_bind_matrix = inverse_bind_matrices[src];
                    //    dst->name = src->name;

                    //    if (src->has_matrix) {
                    //        const float* m = src->matrix; 
                    //    }
                    //    else {
                    //        Vector3F translation = Vector3F(0, 0, 0);
                    //        Vector4F rotation = Vector4F(0, 0, 0, 1);
                    //        Vector3F scale = Vector3F(1, 1, 1);

                    //        if (src->has_translation) {
                    //            dst->position = Vector3F(src->translation[0], src->translation[1], src->translation[2]);
                    //        }
                    //        if (src->has_rotation) {
                    //            dst->rotation = Vector4F(src->rotation[0], src->rotation[1], src->rotation[2], src->rotation[3]);
                    //        }
                    //        if (src->has_scale) {
                    //            dst->scale = Vector3F(src->scale[0], src->scale[1], src->scale[2]);
                    //        }

                    //    }

                    //    context.dstParent->children.push_back(dst);


                    //    if (src->children_count)
                    //    {
                    //        stack.push_back(context);
                    //        context.dstParent = dst;
                    //        context.srcNodes = src->children;
                    //        context.srcCount = src->children_count;
                    //    }
                    //    else
                    //    {
                    //        // go up the stack until we find a node where some nodes are left
                    //        while (context.srcCount == 0 && !stack.empty())
                    //        {
                    //            context = stack.back();
                    //            stack.pop_back();
                    //        }
                    //    }
                    //}
                }

                break;
            }

        }

         

        cgltf_free(objects);
    }

    return std::make_shared<Mesh>(desc);
}

#include <donut/engine/DDSFile.h>
#include <donut/engine/TextureCache.h>
#include <donut/core/vfs/VFS.h>

#include "objload.h"

nvrhi::TextureHandle tex;
std::shared_ptr<Material> mat; 
std::shared_ptr<Mesh> mesh;

std::shared_ptr<Mesh> testglb;

nvrhi::TextureHandle loadTexture(nvrhi::IDevice* device, const char* file) {
    auto cmd = device->createCommandList();

    cmd->open();

    int x, y, comp;
    auto m = stbi_load(file, &x, &y, &comp, 4);

    nvrhi::TextureDesc desc;
    desc.format = nvrhi::Format::RGBA8_UNORM;
    desc.width = x;
    desc.height = y;
    desc.initialState = nvrhi::ResourceStates::Common;
    auto tex = device->createTexture(desc);

    cmd->beginTrackingTextureState(tex, nvrhi::AllSubresources, nvrhi::ResourceStates::Common);
    cmd->writeTexture(tex, 0, 0, m, x * 4 * sizeof(char));
    cmd->setPermanentTextureState(tex, nvrhi::ResourceStates::ShaderResource);
    cmd->commitBarriers();

    cmd->close();
    device->executeCommandList(cmd);
    device->waitForIdle();
    return tex;
}

nvrhi::TextureHandle loadDDSTexture(nvrhi::IDevice* device, const char* file) {
    auto nativeFS = std::make_shared<donut::vfs::NativeFileSystem>();
 
    auto data = nativeFS->readFile(file);
    
    auto cmd = device->createCommandList();
    cmd->open();

    auto r = donut::engine::CreateDDSTextureFromMemory(device, cmd, data,"xxx");

    cmd->close();
    device->executeCommandList(cmd);
    device->waitForIdle();

    return r;
}

void loadOBJ(nvrhi::IDevice* device) {
    Mesh::Desc desc; 

    Mesh::Primitive p;

    Material::Parameters mp;
    mp.metalness = 0.5;
    mat = std::make_shared<Material>(mp);

    p.material = mat;


    obj::Model model = obj::loadModelFromFile("C:/Users/Saineak/Documents/GitHub/RTXPT/Assets/testmodel2.obj");

    // 确保数据一致性
    size_t vertexCount = model.vertex.size() / 3;

    // 创建顶点数组
    for (size_t i = 0; i < vertexCount; ++i) {
        Mesh::Vertex v;
        v.position.x = model.vertex[3 * i];
        v.position.y = model.vertex[3 * i + 1];
        v.position.z = model.vertex[3 * i + 2];

        v.normal.x = model.normal[3 * i];
        v.normal.y = model.normal[3 * i + 1];
        v.normal.z = model.normal[3 * i + 2];

        v.texcoord1.x = model.texCoord[2 * i];
        v.texcoord1.y = model.texCoord[2 * i + 1];

        p.vertices.push_back(v);
    }

    // 获取索引数据（使用默认组）
    auto it = model.faces.find("default");
    if (it != model.faces.end()) {
        const auto& faceIndices = it->second;
        p.indices.reserve(faceIndices.size());

        // 转换索引类型（unsigned short -> uint32_t）
        for (auto index : faceIndices) {
            p.indices.push_back(static_cast<uint32_t>(index));
        }
    }

    desc.primitives.push_back(p);

    mesh = std::make_shared<Mesh>(desc);
}

#define KEY_DOWN(_KEY) ((GetAsyncKeyState(_KEY) & 0x8000) ? 1:0) 

int main() {

	RtxApplication ins; 
    ins.Streamline_InitializePreDevice();
	ins.Init("bistro-programmer-art.scene.json");
    //ins.Init("empty.scene.json");
 
    //if (!tex) {
    //    tex = loadTexture(ins.GetDevice(), "C:/Users/Saineak/Documents/GitHub/RTXPT/Assets/test/picture11-vert.jpg");
    //}

    //loadOBJ(ins.GetDevice());
 
    //testglb = loadgltf("C:/Users/Saineak/Documents/GitHub/RTXPT/Assets/test/test.glb");

    //auto light = std::make_shared<SpotLightEntity>();
    //light->SetRadius(0.1);
    ////light->SetAngularSize(2);
    //light->SetIntensity(10);
    //light->SetDirection({0,-1,0});
    //light->SetInnerAngle(35);
    //light->SetOuterAngle(45);


    //auto env = loadDDSTexture(ins.GetDevice(), "C:/Users/Saineak/Documents/GitHub/RTXPT/Assets/EnvironmentMaps/kloppenheim_06_puresky_4k_cube_bc6u.dds");

    //ins.GetScene()->EnvironmentMap.SetTexture(env);
    ////ins.GetScene()->EnvironmentMap.SetTintColor({1,0,0}); 
    //

    //auto entity = std::make_shared<SkinnedMeshEntity>(testglb);
    //auto entity2 = std::make_shared<SkinnedMeshEntity>(testglb);


    //ins.GetScene()->AddEntity(light);

    //ins.GetScene()->AddEntity(entity);
    //ins.GetScene()->AddEntity(entity2);
    //ins.GetScene()->Refresh();
    //

    //entity->SetScale({ 1, 1, 1 });

 
	float time = 0.0f;
	while (!ins.IsShouldExit())
	{
       // entity->SetRotation({ 1.0f, 0.0f, 0.0f ,cos(time) });
        POINT p;
        GetCursorPos(&p);

        float r = (float(p.x) / 10) * (float)0.01745329222222;
        float s = sin(r);
        float c = cos(r);

        float v[4][4] = {
            { c, 0.0f, s, 0.0f },
            { 0.0f, 1.0f, 0.0f, 0.0f },
            { -s, 0.0f, c, 0.0f },
            { 10.0f, 10.0f, 0.0f, 0.0f }
        };

        float v2[4][4] = {
            { 1.0f, 0.0f, 0.0f, 0.0f },
            { 0.0f, 1.0f, 0.0f, 0.0f },
            { 0.0f, 0.0f, 1.0f, 0.0f },
            { 0.0f, 0.0f, 0.0f, 1.0f }
        };


        float tm[4][4] = {
                { 1.0f, 0.0f, 0.0f, 0.0f },
                { 0.0f, cos(time), 0.0f, 0.0f },
                { 0.0f, 0.0f, 1.0f, 0.0f },
                { 0.0f, cos(time) * 50, 0.0f, 1.0f }
        };

      //  entity->SetMatrix(Matrix4x4(&tm[0][0]));

       // entity->SetUseMatrix(true);

     /*   if (KEY_DOWN('F')) {
             
            mat->GetParameters().base_or_diffuse_texture = tex;  
            mat->UpdateParameters();
            entity->SetPosition(ins.GetScene()->GetCameraPosition());

            printf("\n%f, %f, %f \n", ins.GetScene()->GetCameraPosition().x, ins.GetScene()->GetCameraPosition().y, ins.GetScene()->GetCameraPosition().z);
        }      

        if (KEY_DOWN('R')) {
            light->SetPosition(ins.GetScene()->GetCameraPosition());

        }

        if (KEY_DOWN('T')) {
            light->SetIntensity(abs(cos(time)) * 10);
            entity->GetJointTree()->children[0]->children[0]->children[0]->SetPosition({ cos(time) ,1,0 });
        }*/

      //  ins.UpdateWindowInfo(1.5, true, true);
        ins.BeginTick(); 
       // ins.GetScene()->SetCameraPosition(Vector3F(-5, -5, 0));
       // ins.GetScene()->SetCameraRotation(0, p.y/10, p.x/10);
      //  ins.GetScene()->SetCameraFOV(p.x/10);
        ins.GetRenderer()->SetCameraFixRotation(90, 0, 90);
        ins.GetRenderer()->EnvironmentMap.SetRotation(-90, 0, 0);

        //if (KEY_DOWN('B')) {
            //ins.GetScene()->SetCustormViewMatrix(Matrix4x4(&v[0][0]));
       // }

        ins.GetRenderer()->Render();
        ins.EndTick();
 

		time += 0.016f;
	}
 
	return 0;
}
