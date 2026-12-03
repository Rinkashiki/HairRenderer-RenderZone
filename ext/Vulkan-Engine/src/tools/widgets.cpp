#include <engine/tools/widgets.h>
#include <unordered_set>

VULKAN_ENGINE_NAMESPACE_BEGIN
using namespace Core;
namespace Tools {

void Panel::render(ImVec2 extent) {
    m_pixelExtent = {m_extent.x * extent.x, m_extent.y * extent.y};
    ImGui::SetNextWindowPos(
        {m_position.x * extent.x, m_position.y * extent.y}, (ImGuiWindowFlags)m_flags == ImGuiWindowFlags_NoMove ? ImGuiCond_Always : ImGuiCond_Once);
    ImGui::SetNextWindowSize(
        {m_extent.x * extent.x, m_extent.y * extent.y}, (ImGuiWindowFlags)m_flags == ImGuiWindowFlags_NoMove ? ImGuiCond_Always : ImGuiCond_Once);
    ImGui::SetNextWindowCollapsed(m_collapsed, ImGuiCond_Once);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, m_rounding);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, m_padding);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, m_minExtent);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, m_borderSize);
    if (m_color.x > -1)
        ImGui::PushStyleColor(ImGuiCol_MenuBarBg, m_color);

    if (m_open)
    {
        if (ImGui::Begin(m_title,
                         m_closable ? &m_open : NULL,
                         m_collapsable ? (ImGuiWindowFlags)m_flags | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_MenuBar
                                       : (ImGuiWindowFlags)m_flags | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse))
        {
            //     ImGui::SetWindowPos({m_position.x * m_parentOverlay->get_extent().x, m_position.y *
            //     m_parentOverlay->get_extent().y});
            // if (m_resized)
            // {
            //     m_resized = false;
            // }

            for (auto widget : m_children)
                widget->render();
        }

        ImGui::End();
    }
    if (m_color.x > -1)
        ImGui::PopStyleColor();
    ImGui::PopStyleVar(4);
}
void TextLine::render() {
    switch (m_type)
    {
    case SIMPLE:
        ImGui::Text(m_text);
        break;
    case WARPED:
        ImGui::TextWrapped(m_text);
        break;
    case COLORIZED:
        ImGui::TextColored(m_color, m_text);
        break;
    case BULLET:
        ImGui::BulletText(m_text);
        break;
    }
}
#pragma region SCENE EXPLORER
void SceneExplorerWidget::render() {

    if (ImGui::BeginMenuBar())
    {
        if (ImGui::BeginMenu("Add"))
        {
            if (ImGui::MenuItem("Plane"))
            {
                Mesh* plane = new Mesh();
                plane->push_geometry(Geometry::create_quad());
                auto mat = new PhysicallyBasedMaterial();
                plane->push_material(mat);
                plane->set_name("Plane");
                m_scene->add(plane);
            }
            if (ImGui::MenuItem("Cube"))
            {
                Mesh* cube = new Mesh();
                Loaders::load_3D_file(cube, get_engine_resources_path() + "meshes/cube.obj", false);
                auto mat = new PhysicallyBasedMaterial();
                cube->push_material(mat);
                cube->set_name("Box");
                m_scene->add(cube);
            }
            if (ImGui::MenuItem("Sphere"))
            {
                Mesh* sph = new Mesh();
                Loaders::load_3D_file(sph, get_engine_resources_path() + "meshes/sphere.obj", false);
                auto mat = new PhysicallyBasedMaterial();
                sph->push_material(mat);
                sph->set_name("Sphere");
                m_scene->add(sph);
            }

            if (ImGui::MenuItem("Directional Light"))
            {
                DirectionalLight* light = new DirectionalLight(Vec3(0.0, 5.0, 5.0));
                light->set_cast_shadows(false);
                m_scene->add(light);
            }
            if (ImGui::MenuItem("Point Light"))
            {
                PointLight* light = new PointLight();
                light->set_cast_shadows(false);
                m_scene->add(light);
            }
            ImGui::Separator();

            if (ImGui::MenuItem("Import from Disk"))
            {
                ImGuiFileDialog::Instance()->OpenDialog("ChooseMeshFile", "Choose a file", ".obj,.ply,.gltf");
            }
            ImGui::EndMenu();
        }

        ImGui::EndMenuBar();
    }
    if (ImGuiFileDialog::Instance()->Display("ChooseMeshFile", 32, {800.0f, 400.0f}, {1400.0f, 1000.0f}))
    {
        if (ImGuiFileDialog::Instance()->IsOk())
        {
            std::string filePath = ImGuiFileDialog::Instance()->GetFilePathName();

            Mesh* mesh = new Mesh();
            Loaders::load_3D_file(mesh, filePath, true);
            auto mat = new PhysicallyBasedMaterial();
            mesh->push_material(mat);
            mesh->set_name(std::filesystem::path(filePath).filename().string());
            m_scene->add(mesh);
        }

        ImGuiFileDialog::Instance()->Close();
    }
    ImGui::Spacing();

    ImGui::SeparatorText("SCENE EXPLORER");

    static ImGuiTableFlags flags =
        ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_NoBordersInBody /*| ImGuiTableFlags_BordersH*/;

    if (ImGui::BeginTable("2ways", 2, flags, ImVec2(m_parent->get_pixel_extent().x * 0.95f, m_parent->get_pixel_extent().y * 0.3f)))
    {
        ImGui::TableSetupColumn(" Name", ImGuiTableColumnFlags_NoHide);
        ImGui::TableSetupColumn("Active", ImGuiTableColumnFlags_WidthFixed, 3 * 18.0f);
        ImGui::TableHeadersRow();

        // Simple storage to output a dummy file-system.
        struct MyTreeNode {
            Object3D*   obj;
            const char* Name;
            const char* Type;
            int         ChildIdx;
            int         ChildCount;
            bool        selected;
            static void DisplayNode(MyTreeNode* node, std::vector<MyTreeNode> all_nodes) {
            }
        };

        auto                    objs = m_scene->get_children();
        std::vector<MyTreeNode> nodes;
        int                     counter = 0;

        for (auto obj : objs)
        {
            displayObject(obj, counter);
        }

        ImGui::EndTable();
    }
    ImGui::Spacing();
    ImGui::SeparatorText("Ambient Light");
    const char* ambientType[]  = {"CONSTANT", "ENVIROMENT"};
    static int  currentAmbient = static_cast<int>(m_scene->use_IBL());
    if (ImGui::Combo("Ambient Type", &currentAmbient, ambientType, IM_ARRAYSIZE(ambientType)))
    {
        switch (currentAmbient)
        {
        case 0:
            m_scene->set_use_IBL(false);
            break;
        case 1:
            m_scene->set_use_IBL(true);
            break;
        }
    };
    if (currentAmbient == 0)
    {
        Vec3 ambientColor = m_scene->get_ambient_color();
        if (ImGui::ColorEdit3("Ambient Color", (float*)&ambientColor))
        {
            m_scene->set_ambient_color(ambientColor);
        }
    }
    float ambientIntensity = m_scene->get_ambient_intensity();
    if (ImGui::DragFloat("Ambient Intensity", &ambientIntensity, 0.05f, 0.0f, 1.0f))
    {
        m_scene->set_ambient_intensity(ambientIntensity);
    }
    ImGui::Spacing();
    if (m_scene->get_skybox())
    {
        Skybox* sky = m_scene->get_skybox();
        ImGui::SeparatorText("Skybox");
        bool skyboxActive = sky->is_active();
        if (ImGui::Checkbox("Active", &skyboxActive))
        {
            sky->set_active(skyboxActive);
        }
        float skyIntensity = sky->get_intensity();
        if (ImGui::DragFloat("Env. Color Intensity", &skyIntensity, 0.05f, 0.0f, 2.0f))
        {
            sky->set_color_intensity(skyIntensity);
        }
        float skyRotation = sky->get_rotation();
        if (ImGui::DragFloat("Env. Rotation", &skyRotation, 1.0f, 0.0f, 360.0f))
        {
            sky->set_rotation(skyRotation);
        }
    }

    ImGui::Spacing();
    ImGui::SeparatorText("Fog");
    ImGui::Spacing();
    bool useFog = m_scene->is_fog_enabled();
    if (ImGui::Checkbox("Use Exponential Fog", &useFog))
    {
        m_scene->enable_fog(useFog);
    }
    if (useFog)
    {
        Vec3 fogColor = m_scene->get_fog_color();
        if (ImGui::ColorEdit3("Fog Color", (float*)&fogColor))
        {
            m_scene->set_fog_color(fogColor);
        }
        float fogDensity = m_scene->get_fog_intensity();
        if (ImGui::DragFloat("Density", &fogDensity, .5f, 0.0f, 1000.0f))
        {
            m_scene->set_fog_intensity(fogDensity);
        }
    }
    ImGui::SeparatorText("Accel. Structures");
    if (ImGui::Button("Update"))
    {
        m_scene->update_AS(true);
    }
    ImGui::Spacing();
    ImGui::Separator();
}
void SceneExplorerWidget::displayObject(Object3D* const obj, int& counter) {
    auto tpe = obj->get_type();

    ImGui::PushID(counter);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    std::string name = obj->get_name();

    ImGuiTreeNodeFlags nodeFlags =
        ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_Bullet | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanFullWidth;
    if (obj == m_selectedObject)
        nodeFlags |= ImGuiTreeNodeFlags_Selected;
    if (ImGui::TreeNodeEx(name.c_str(), nodeFlags))
    {
        if (ImGui::IsItemClicked())
            set_selected_object(obj, false); // already on screen — no need to scroll
    };
    if (obj == m_selectedObject && m_scrollToSelection)
    {
        ImGui::SetScrollHereY(0.5f);
        m_scrollToSelection = false;
    }

    ImGui::TableNextColumn();
    if (ImGui::Button(obj->is_active() ? "true" : "false"))
    {
        obj->set_active(!obj->is_active());
    }
    ImGui::PopID();

    counter++;

    ImGui::Indent();
    for (auto child : obj->get_children())
        displayObject(child, counter);
    ImGui::Unindent();
}
void Profiler::render() {
    ImGui::Text(" %.3f ms/frame (%.1f FPS)", 1000.0f / ImGui::GetIO().Framerate, ImGui::GetIO().Framerate);
}
void Space::render() {
    ImGui::Spacing();
}
void Separator::render() {
    !m_text ? ImGui::Separator() : ImGui::SeparatorText(m_text);
}
#pragma region OBJECT EXPLORER

void ObjectExplorerWidget::render() {
    if (!m_object)
    {
        ImGui::Text("Select an object in the scene explorer");
        return;
    }

    std::string str = m_object->get_name();
    std::transform(str.begin(), str.end(), str.begin(), ::toupper);
    ImGui::BulletText(str.c_str());

    ImGui::SeparatorText("Transform");
    const float PI = 3.14159265359f;

    float position[3] = {m_object->get_position().x, m_object->get_position().y, m_object->get_position().z};
    if (ImGui::DragFloat3("Position", position, 0.1f))
    {
        m_object->set_position(Vec3(position[0], position[1], position[2]));
    };
    float rotation[3] = {(m_object->get_rotation().x), (m_object->get_rotation().y), (m_object->get_rotation().z)};
    if (ImGui::DragFloat3("Rotation", rotation, 0.1f))
    {
        m_object->set_rotation(Vec3(rotation[0], rotation[1], rotation[2]));
    };
    float scale[3] = {m_object->get_scale().x, m_object->get_scale().y, m_object->get_scale().z};
    if (ImGui::DragFloat3("Scale", scale, 0.1f))
    {
        m_object->set_scale(Vec3(scale[0], scale[1], scale[2]));
    };
    if (m_object->get_type() == ObjectType::MESH)
    {
        ImGui::SeparatorText("Mesh");
        Mesh* model = static_cast<Mesh*>(m_object);

        int faceCount   = 0;
        int vertexCount = 0;
        for (size_t i = 0; i < model->get_num_geometries(); i++)
        {
            vertexCount += (int)get_VAO(model->get_geometry(i))->vertexCount;
            faceCount += (int)get_VAO(model->get_geometry(i))->indexCount / 3;
        }

        ImGui::BeginTable("Mesh Details", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_NoBordersInBody);

        ImGui::TableSetupColumn("Mesh", ImGuiTableColumnFlags_NoHide);
        ImGui::TableSetupColumn("Active", ImGuiTableColumnFlags_WidthFixed, m_parent->get_pixel_extent().x * 0.5f);
        // ImGui::TableSetupColumn("");

        // ImGui::table

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextWrapped("File route");
        ImGui::TableNextColumn();
        ImGui::Text(model->get_file_route().c_str());

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Text("Total geometries");
        ImGui::TableNextColumn();
        ImGui::Text(std::to_string(model->get_num_geometries()).c_str());

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Text("Total face count");
        ImGui::TableNextColumn();
        ImGui::Text(std::to_string(faceCount).c_str());

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Text("Total vertex count");
        ImGui::TableNextColumn();
        ImGui::Text(std::to_string(vertexCount).c_str());

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Text("Instanced");
        ImGui::TableNextColumn();
        ImGui::Text("False");

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Text("Cast shadows");
        ImGui::TableNextColumn();
        bool shadows = model->cast_shadows();
        if (ImGui::Checkbox("", &shadows))
        {
            model->cast_shadows(shadows);
        };

        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Text("Affected by fog");
        ImGui::TableNextColumn();
        bool fog = model->affected_by_fog();
        if (ImGui::Checkbox("", &fog))
        {
            model->affected_by_fog(fog);
        };

        ImGui::EndTable();

        ImGui::SeparatorText("Material");
        ImGui::BeginTable("Mesh Details", 1, ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_NoBordersInBody);
        ImGui::TableSetupColumn("Material", ImGuiTableColumnFlags_NoHide);

        // Submesh slots often point to the same IMaterial instance, which produced
        // duplicated property blocks in the GUI. Skip slots whose material was
        // already drawn this frame.
        std::unordered_set<IMaterial*> seenMaterials;
        for (size_t i = 0; i < model->get_num_materials(); i++)
        {
            IMaterial* slotMat = model->get_material(i);
            if (!slotMat || !seenMaterials.insert(slotMat).second)
                continue;

            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            // Without a PushID per slot, identical widget labels across materials
            // collide in ImGui's ID stack and edits leak between all instances.
            ImGui::PushID((int)i);
            ImGui::SeparatorText(("Material slot " + std::to_string(i)).c_str());

            bool test = model->get_material(i)->get_parameters().depthTest;
            if (ImGui::Checkbox("Depth Test", &test))
            {
                model->get_material(i)->enable_depth_test(test);
            }
            bool write = model->get_material(i)->get_parameters().depthWrite;
            if (ImGui::Checkbox("Depth Write", &write))
            {
                model->get_material(i)->enable_depth_writes(write);
            }

            bool culling = model->get_material(i)->get_parameters().faceCulling;
            if (ImGui::Checkbox("Enable face culling", &culling))
            {
                model->get_material(i)->set_enable_culling(culling);
            }
            if (culling)
            {
                const char* faceVisibility[]      = {"FRONT", "BACK"};
                static int  currentFaceVisibility = model->get_material(i)->get_parameters().culling;
                if (ImGui::Combo("Face", &currentFaceVisibility, faceVisibility, IM_ARRAYSIZE(faceVisibility)))
                {
                    MaterialSettings parameters = model->get_material(i)->get_parameters();
                    switch (currentFaceVisibility)
                    {
                    case 0:
                        model->get_material(i)->set_culling_type(FRONT_CULLING);
                        break;
                    case 1:
                        model->get_material(i)->set_culling_type(BACK_CULLING);
                        break;
                    }
                };
            }
            bool alphatest = model->get_material(i)->get_parameters().alphaTest;
            if (ImGui::Checkbox("Alpha Test", &alphatest))
            {
                model->get_material(i)->enable_alpha_test(alphatest);
            }
            bool blending = model->get_material(i)->get_parameters().blending;
            if (ImGui::Checkbox("Blending", &blending))
            {
                model->get_material(i)->enable_blending(blending);
            }
            // ImGui::Text("BLENDING AND OPACITY UNSUPORTED FOR NOW");
            // const char *blendingType[] = {"NORMAL", "ADDITIVE", "CUSTOM"};
            // static int currentBlending = model->get_material(i)->get_parameters().blending;
            // if (ImGui::Combo("Blending function", &currentBlending, blending, IM_ARRAYSIZE(blending)))
            // {
            //     switch (currentBlending)
            //     {
            //     case 0:
            //         // model->getMaterialReference(i)->setBlending(BlendingType::NORMAL);
            //         break;
            //     case 1:
            //         // model->getMaterialReference(i)->setBlending(BlendingType::ADDITIVE);
            //         break;
            //     case 2:
            //         // model->getMaterialReference(i)->setBlending(BlendingType::CUSTOM);
            //         break;
            //     }
            // };
            ImGui::Separator();
            ImVec2 texSize = {160, 160};
            if (model->get_material(i)->get_type() == IMaterial::Type::PBR_TYPE)
            {
                PhysicallyBasedMaterial* mat    = static_cast<PhysicallyBasedMaterial*>(model->get_material(i));
                Vec3                     albedo = mat->get_albedo();
                if (ImGui::ColorEdit3("Albedo", (float*)&albedo))
                {
                    mat->set_albedo(Vec4{albedo, 1.0f});
                };
                if (mat->get_albedo_texture())
                {
                    float albedoWeight = mat->get_albedo_weight();
                    if (ImGui::DragFloat("Albedo Text Weight", &albedoWeight, 0.05f, 0.0f, 1.0f))
                    {
                        mat->set_albedo_weight(albedoWeight);
                    }
                    ImGui::Image(get_image(mat->get_albedo_texture())->GUIReadHandle, texSize);
                }
                float opacity = mat->get_opacity();
                if (ImGui::DragFloat("Opacity", &opacity, 0.05f, 0.0f, 1.0f))
                {
                    mat->set_opacity(opacity);
                }
                if (mat->get_albedo_texture())
                {
                    float weight = mat->get_opacity_weight();
                    if (ImGui::DragFloat("Op. Text Weight", &weight, 0.05f, 0.0f, 1.0f))
                    {
                        mat->set_opacity_weight(weight);
                    }
                }
                bool refl = mat->reflective();
                if (ImGui::Checkbox("Is Refelctive", &refl))
                {
                    mat->reflective(refl);
                }
                ImGui::Spacing();
                if (mat->get_normal_texture())
                {
                    ImGui::Image(get_image(mat->get_normal_texture())->GUIReadHandle, texSize);
                }
                ImGui::Spacing();

                float metallic  = mat->get_metalness();
                float roughness = mat->get_roughness();
                float ao        = mat->get_occlusion();
                if (mat->get_mask_type() == MaskType::NO_MASK)
                {

                    if (ImGui::DragFloat("Metalness", &metallic, 0.05f, 0.0f, 1.0f))
                    {
                        mat->set_metalness(metallic);
                    }
                    if (mat->get_metallic_texture())
                    {
                        float weight = mat->get_metalness_weight();
                        if (ImGui::DragFloat("Metal. Text Weight", &weight, 0.05f, 0.0f, 1.0f))
                        {
                            mat->set_metalness_weight(weight);
                        }
                        ImGui::Image(get_image(mat->get_metallic_texture())->GUIReadHandle, texSize);
                    }
                    if (ImGui::DragFloat("Roughness", &roughness, 0.05f, 0.0f, 1.0f))
                    {
                        mat->set_roughness(roughness);
                    }
                    if (mat->get_roughness_texture())
                    {
                        float weight = mat->get_roughness_weight();
                        if (ImGui::DragFloat("Rough. Text Weight", &weight, 0.05f, 0.0f, 1.0f))
                        {
                            mat->set_roughness_weight(weight);
                        }
                        ImGui::Image(get_image(mat->get_roughness_texture())->GUIReadHandle, texSize);
                    }
                    if (ImGui::DragFloat("Occlusion", &ao, 0.05f, 0.0f, 1.0f))
                    {
                        mat->set_occlusion(ao);
                    }
                    if (mat->get_occlusion_texture())
                    {
                        float weight = mat->get_occlusion_weight();
                        if (ImGui::DragFloat("AO Text Weight", &weight, 0.05f, 0.0f, 1.0f))
                        {
                            mat->set_occlusion_weight(weight);
                        }
                        ImGui::Image(get_image(mat->get_occlusion_texture())->GUIReadHandle, texSize);
                    }
                } else
                {
                    switch (mat->get_mask_type())
                    {
                    case MaskType::UNREAL_ENGINE:
                        break;
                        ImGui::Text("Unreal Mask");
                    case MaskType::UNITY_HDRP:
                        ImGui::Text("Unity HDRP Mask");
                        break;
                    case MaskType::UNITY_URP:
                        ImGui::Text("Unity URP Mask");
                        break;
                    }
                    if (mat->get_mask_texture())
                    {
                        if (ImGui::DragFloat("Metalness", &metallic, 0.05f, 0.0f, 1.0f))
                        {
                            mat->set_metalness(metallic);
                        }
                        float mweight = mat->get_metalness_weight();
                        if (ImGui::DragFloat("Metal. Text Weight", &mweight, 0.05f, 0.0f, 1.0f))
                        {
                            mat->set_metalness_weight(mweight);
                        }
                        if (ImGui::DragFloat("Roughness", &roughness, 0.05f, 0.0f, 1.0f))
                        {
                            mat->set_roughness(roughness);
                        }
                        float rweight = mat->get_roughness_weight();
                        if (ImGui::DragFloat("Rough. Text Weight", &rweight, 0.05f, 0.0f, 1.0f))
                        {
                            mat->set_roughness_weight(rweight);
                        }
                        if (ImGui::DragFloat("Occlusion", &ao, 0.05f, 0.0f, 1.0f))
                        {
                            mat->set_occlusion(ao);
                        }
                        float oweight = mat->get_occlusion_weight();
                        if (ImGui::DragFloat("AO Text Weight", &oweight, 0.05f, 0.0f, 1.0f))
                        {
                            mat->set_occlusion_weight(oweight);
                        }
                        ImGui::Image(get_image(mat->get_mask_texture())->GUIReadHandle, texSize);
                    }
                }

                Vec3 emission = mat->get_emissive_color();
                if (ImGui::ColorEdit3("Emission", (float*)&emission))
                {
                    mat->set_emissive_color(emission);
                };
                float emissionIntensity = mat->get_emission_intensity();
                if (ImGui::DragFloat("Emission Intensity", &emissionIntensity, 0.5f, 0.0f, 50.0f))
                {
                    mat->set_emission_intensity(emissionIntensity);
                }
                if (mat->get_emissive_texture())
                {
                    float emissionW = mat->get_emissive_weight();
                    if (ImGui::DragFloat("Emission Text Weight", &emissionW, 0.05f, 0.0f, 1.0f))
                    {
                        mat->set_emissive_weight(emissionW);
                    }
                    ImGui::Image(get_image(mat->get_emissive_texture())->GUIReadHandle, texSize);
                }

                ImGui::Separator();
                float tile_u = mat->get_tile().x;
                float tile_v = mat->get_tile().y;
                if (ImGui::DragFloat("Tile U", &tile_u, 0.5f, -100.0f, 100.0f))
                {
                    mat->set_tile({tile_u, mat->get_tile().y});
                }
                if (ImGui::DragFloat("Tile V", &tile_v, 0.5f, -100.0f, 100.0f))
                {
                    mat->set_tile({mat->get_tile().x, tile_v});
                }

                ImGui::Separator();
                // Sheen color is no longer authored — it is derived in-shader from
                // the averaged SSS scatter-distance LUT. Only intensity is exposed.
                float sheenIntensity = mat->get_sheen_intensity();
                if (ImGui::DragFloat("Sheen Intensity", &sheenIntensity, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_sheen_intensity(sheenIntensity);
                }

                ImGui::SeparatorText("Wrinkle/Strain");

                float s = mat->get_wrinkle_strain_strength();
                if (ImGui::DragFloat("Wrinkle/Strain strength", &s, 0.05f, 0.0f, 3.0f, "%.4f"))
                    mat->set_wrinkle_strain_strength(s);

                ImGui::Separator();
            }
            if (model->get_material(i)->get_type() == IMaterial::Type::LEAF_TYPE)
            {
                LeafMaterial* mat    = static_cast<LeafMaterial*>(model->get_material(i));
                Vec3          albedo = mat->get_albedo();
                if (ImGui::ColorEdit3("Albedo", (float*)&albedo))
                {
                    mat->set_albedo(albedo);
                };
                if (mat->get_albedo_texture())
                {
                    float albedoWeight = mat->get_albedo_weight();
                    if (ImGui::DragFloat("Albedo Text Weight", &albedoWeight, 0.05f, 0.0f, 1.0f))
                    {
                        mat->set_albedo_weight(albedoWeight);
                    }
                    ImGui::Image(get_image(mat->get_albedo_texture())->GUIReadHandle, texSize);
                }
                float opacity = mat->get_opacity();
                if (ImGui::DragFloat("Opacity", &opacity, 0.05f, 0.0f, 1.0f))
                {
                    mat->set_opacity(opacity);
                }
                if (mat->get_albedo_texture())
                {
                    float weight = mat->get_opacity_weight();
                    if (ImGui::DragFloat("Op. Text Weight", &weight, 0.05f, 0.0f, 1.0f))
                    {
                        mat->set_opacity_weight(weight);
                    }
                }
                ImGui::Spacing();
                if (mat->get_normal_texture())
                {
                    ImGui::Image(get_image(mat->get_normal_texture())->GUIReadHandle, texSize);
                }
                ImGui::Spacing();

                float roughness = mat->get_roughness();
                if (ImGui::DragFloat("Roughness", &roughness, 0.05f, 0.0f, 1.0f))
                {
                    mat->set_roughness(roughness);
                }
                if (mat->get_roughness_texture())
                {
                    float weight = mat->get_roughness_weight();
                    if (ImGui::DragFloat("Rough. Text Weight", &weight, 0.05f, 0.0f, 1.0f))
                    {
                        mat->set_roughness_weight(weight);
                    }
                    ImGui::Image(get_image(mat->get_roughness_texture())->GUIReadHandle, texSize);
                }
                float ao = mat->get_occlusion();
                if (ImGui::DragFloat("Occlusion", &ao, 0.05f, 0.0f, 1.0f))
                {
                    mat->set_occlusion(ao);
                }
                if (mat->get_occlusion_texture())
                {
                    float weight = mat->get_occlusion_weight();
                    if (ImGui::DragFloat("AO Text Weight", &weight, 0.05f, 0.0f, 1.0f))
                    {
                        mat->set_occlusion_weight(weight);
                    }
                    ImGui::Image(get_image(mat->get_occlusion_texture())->GUIReadHandle, texSize);
                }

                ImGui::SeparatorText("Transmission");
                Vec3 specTrans = mat->get_spec_trans();
                if (ImGui::ColorEdit3("Specular Trans.", (float*)&specTrans))
                {
                    mat->set_spec_trans(specTrans);
                }
                float diffTrans = mat->get_diff_trans();
                if (ImGui::DragFloat("Diffuse Trans.", &diffTrans, 0.01f, 0.0f, 2.0f))
                {
                    mat->set_diff_trans(diffTrans);
                }

                ImGui::Separator();
                float tile_u = mat->get_tile().x;
                float tile_v = mat->get_tile().y;
                if (ImGui::DragFloat("Tile U", &tile_u, 0.5f, -100.0f, 100.0f))
                {
                    mat->set_tile({tile_u, mat->get_tile().y});
                }
                if (ImGui::DragFloat("Tile V", &tile_v, 0.5f, -100.0f, 100.0f))
                {
                    mat->set_tile({mat->get_tile().x, tile_v});
                }
                ImGui::Separator();
            }
            if (model->get_material(i)->get_type() == IMaterial::Type::LEAF_V2_TYPE)
            {
                LeafV2Material* mat    = static_cast<LeafV2Material*>(model->get_material(i));
                Vec3            albedo = mat->get_albedo();
                if (ImGui::ColorEdit3("Albedo (c_r)", (float*)&albedo))
                {
                    mat->set_albedo(albedo);
                };
                if (mat->get_albedo_texture())
                {
                    float albedoWeight = mat->get_albedo_weight();
                    if (ImGui::DragFloat("Albedo Text Weight", &albedoWeight, 0.05f, 0.0f, 1.0f))
                    {
                        mat->set_albedo_weight(albedoWeight);
                    }
                    ImGui::Image(get_image(mat->get_albedo_texture())->GUIReadHandle, texSize);
                }
                float opacity = mat->get_opacity();
                if (ImGui::DragFloat("Opacity", &opacity, 0.05f, 0.0f, 1.0f))
                {
                    mat->set_opacity(opacity);
                }
                if (mat->get_albedo_texture())
                {
                    float weight = mat->get_opacity_weight();
                    if (ImGui::DragFloat("Op. Text Weight", &weight, 0.05f, 0.0f, 1.0f))
                    {
                        mat->set_opacity_weight(weight);
                    }
                }
                ImGui::Spacing();
                if (mat->get_normal_texture())
                {
                    ImGui::Image(get_image(mat->get_normal_texture())->GUIReadHandle, texSize);
                }
                ImGui::Spacing();

                float roughness = mat->get_roughness();
                if (ImGui::DragFloat("Roughness", &roughness, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_roughness(roughness);
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Perceptual; reflection GGX alpha_r = roughness^2");
                if (mat->get_roughness_texture())
                {
                    float weight = mat->get_roughness_weight();
                    if (ImGui::DragFloat("Rough. Text Weight", &weight, 0.05f, 0.0f, 1.0f))
                    {
                        mat->set_roughness_weight(weight);
                    }
                    ImGui::Image(get_image(mat->get_roughness_texture())->GUIReadHandle, texSize);
                }
                float ior = mat->get_ior();
                if (ImGui::DragFloat("IOR (eta)", &ior, 0.005f, 1.01f, 2.0f, "%.3f"))
                {
                    mat->set_ior(ior);
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Sets F0 for the specular lobe, E and the dual-microfacet lobe");
                float ao = mat->get_occlusion();
                if (ImGui::DragFloat("Occlusion", &ao, 0.05f, 0.0f, 1.0f))
                {
                    mat->set_occlusion(ao);
                }
                if (mat->get_occlusion_texture())
                {
                    float weight = mat->get_occlusion_weight();
                    if (ImGui::DragFloat("AO Text Weight", &weight, 0.05f, 0.0f, 1.0f))
                    {
                        mat->set_occlusion_weight(weight);
                    }
                    ImGui::Image(get_image(mat->get_occlusion_texture())->GUIReadHandle, texSize);
                }

                ImGui::SeparatorText("Transmission");
                Vec3 transmittance = mat->get_transmittance();
                if (ImGui::ColorEdit3("Transmittance (T)", (float*)&transmittance, ImGuiColorEditFlags_Float))
                {
                    mat->set_transmittance(transmittance);
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Tint of the whole transmission: T * [(1 - w)(1 - E)(1 - E) c_r / pi + w tau_dm]");
                float transDirectionality = mat->get_transmission_directionality();
                if (ImGui::DragFloat("Transmission Directionality (w)", &transDirectionality, 0.005f, 0.0f, 1.0f))
                {
                    mat->set_transmission_directionality(transDirectionality);
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Blend between diffuse and directional transmission (0..1):\n(1 - w) * diffuse + w * tau_dm. Thin leaves: high w.");
                float transRoughness = mat->get_trans_roughness();
                if (ImGui::DragFloat("Trans. Roughness", &transRoughness, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_trans_roughness(transRoughness);
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Perceptual; dual-microfacet GGX alpha_t = roughness^2");
                float relativeRoughness = mat->get_relative_roughness();
                if (ImGui::DragFloat("Relative Roughness", &relativeRoughness, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_relative_roughness(relativeRoughness);
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Dual-microfacet slab blend alpha_2 (Dai's alpha):\n"
                                      "1 = rough light-side face, smooth viewed face\n"
                                      "0 = smooth light-side face, rough viewed face\n"
                                      "0.5 = geometric mean");

                ImGui::Separator();
                float tile_u = mat->get_tile().x;
                float tile_v = mat->get_tile().y;
                if (ImGui::DragFloat("Tile U", &tile_u, 0.5f, -100.0f, 100.0f))
                {
                    mat->set_tile({tile_u, mat->get_tile().y});
                }
                if (ImGui::DragFloat("Tile V", &tile_v, 0.5f, -100.0f, 100.0f))
                {
                    mat->set_tile({mat->get_tile().x, tile_v});
                }
                ImGui::Separator();
            }
#pragma region EPIC
            if (IMaterial::is_epic_hair_family(model->get_material(i)->get_type()))
            {
                HairEpicMaterial* mat = static_cast<HairEpicMaterial*>(model->get_material(i));

                // bool usePigments = mat->use_pigmentation();
                // if (ImGui::Checkbox("Use pigments", &usePigments))
                // {
                //     mat->use_pigmentation(usePigments);
                // }
                // if (usePigments)
                // {
                float eu = mat->get_eumelanine();
                if (ImGui::DragFloat("Melanine", &eu, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_eumelanine(eu);
                }
                float ph = mat->get_pheomelanine();
                if (ImGui::DragFloat("Redness", &ph, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_pheomelanine(ph);
                }
                float cc = mat->get_pigment_scale();
                if (ImGui::DragFloat("Concentrarion", &cc, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_pigment_scale(cc);
                }
                // } else
                // {
                //     // Vec3 sigma = mat->get_absorption();
                //     // if (ImGui::DragFloat3("Sigma A", (float*)&sigma, 0.1, 0.0, 2.0))
                //     // {
                //     //     mat->set_absoption(sigma);
                //     // };
                //     // ImGui UI code
                //     Vec3 baseColor = mat->get_base_color();
                //     if (ImGui::ColorEdit3("Base Color", (float*)&baseColor))
                //     {
                //         mat->set_base_color(baseColor);
                //     }
                // }

                float thickness = mat->get_thickness();
                if (ImGui::DragFloat("Thickness", &thickness, 0.0001f, 0.0f, 1.0f))
                {
                    mat->set_thickness(thickness);
                }

                bool r = mat->get_R();
                if (ImGui::Checkbox("Reflection (R)", &r))
                {
                    mat->set_R(r);
                }
                float rPower = mat->get_Rpower();
                if (ImGui::DragFloat("Reflection Power (R)", &rPower, 0.1f, 0.0f, 10.0f))
                {
                    mat->set_Rpower(rPower); // Update reflection power
                }

                bool tt = mat->get_TT();
                if (ImGui::Checkbox("Transmitance (TT)", &tt))
                {
                    mat->set_TT(tt); // Update transmittance
                }

                float ttPower = mat->get_TTpower();
                if (ImGui::DragFloat("Transmitance Power (TT)", &ttPower, 0.1f, 0.0f, 10.0f))
                {
                    mat->set_TTpower(ttPower); // Update transmittance power
                }

                bool trt = mat->get_TRT();
                if (ImGui::Checkbox("Second Reflection (TRT)", &trt))
                {
                    mat->set_TRT(trt); // Update second reflection
                }

                float trtPower = mat->get_TRTpower();
                if (ImGui::DragFloat("Second Reflection Power (TRT)", &trtPower, 0.1f, 0.0f, 20.0f))
                {
                    mat->set_TRTpower(trtPower); // Update second reflection power
                }

                float roughness = mat->get_roughness();
                if (ImGui::DragFloat("Roughness", &roughness, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_roughness(roughness); // Update roughness
                }
                float spec = mat->get_specular();
                if (ImGui::DragFloat("Specular", &spec, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_specular(spec); // Update
                }
                float met = mat->get_metallic();
                if (ImGui::DragFloat("Metallic", &met, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_metallic(met); // Update roughness
                }

                float shift = mat->get_shift();
                if (ImGui::DragFloat("Shift (degrees)", &shift, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_shift(shift); // Update shift
                }

                float ior = mat->get_ior();
                if (ImGui::DragFloat("Index of Refraction (IOR)", &ior, 0.01f, 1.0f, 2.0f))
                {
                    mat->set_ior(ior); // Update index of refraction
                }

                bool useScatter = mat->get_useScatter();
                if (ImGui::Checkbox("Use Scatter", &useScatter))
                {
                    mat->set_useScatter(useScatter); // Update use scatter
                }
                float boost = mat->get_density_boost();
                if (ImGui::DragFloat("Shadow Density", &boost, 0.005f, 0.0f, 1.0f))
                {
                    mat->set_density_boost(boost); // Update use scatter
                }
                float sboost = mat->get_scatter_boost();
                if (ImGui::DragFloat("Scatter Multiplier", &sboost, 0.1f, 0.1f, 100.0f))
                {
                    mat->set_scatter_boost(sboost);
                }

                bool separableB = mat->useSeparableR();
                if (ImGui::Checkbox("Separable R Term", &separableB))
                {
                    mat->setUseSeparableR(separableB);
                }
                bool leg = mat->useLegacyAbsorption();
                if (ImGui::Checkbox("Use Legacy Absorption", &leg))
                {
                    mat->setUseLegacyAbsorption(leg);
                }
                bool backLit = mat->useBacklit();
                if (ImGui::Checkbox("Use BackLit", &backLit))
                {
                    mat->setUseBacklit(backLit);
                }
                bool clamB = mat->clampBSDFValue();
                if (ImGui::Checkbox("Calmp BSDF Value", &clamB))
                {
                    mat->setClampBSDFValue(clamB);
                }
                bool shadowsAdv = mat->get_adv_shadows();
                if (ImGui::Checkbox("Adv. Shadows", &shadowsAdv))
                {
                    mat->set_adv_shadows(shadowsAdv);
                }
                bool glionts = mat->use_glints();
                if (ImGui::Checkbox("Glints", &glionts))
                {
                    mat->use_glints(glionts);
                }

                float darkening = mat->get_root_darkening();
                if (ImGui::DragFloat("Root Darkening", &darkening, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_root_darkening(darkening);
                }
                float tipfalloff = mat->get_tip_falloff();
                if (ImGui::DragFloat("Root Falloff", &tipfalloff, 0.1f, 0.0f, 20.0f))
                {
                    mat->set_tip_falloff(tipfalloff);
                }
                float bleaching = mat->get_tip_bleaching();
                if (ImGui::DragFloat("Tip Bleaching", &bleaching, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_tip_bleaching(bleaching);
                }
                float varrr = mat->get_variabilty();
                if (ImGui::DragFloat("Color Variation", &varrr, 0.05f, 0.0f, 1.0f))
                {
                    mat->set_variabilty(varrr);
                }

                // Eyelash-only: the lighting-model selector and the params each
                // model reads. Lets a variant be flipped live while comparing.
                if (model->get_material(i)->get_type() == IMaterial::Type::HAIR_STR_EYELASH_TYPE)
                {
                    EyelashMaterial* lash = static_cast<EyelashMaterial*>(mat);

                    ImGui::Separator();
                    const char* variants[] = {"0 Baseline", "1 Matte fiber", "2 Tapered", "3 Coverage"};
                    int         variant    = lash->get_variant();
                    if (ImGui::Combo("Lash Model", &variant, variants, IM_ARRAYSIZE(variants)))
                    {
                        lash->set_variant(variant);
                    }
                    float sheenScale = lash->get_sheen_scale();
                    if (ImGui::DragFloat("Env Sheen Scale", &sheenScale, 0.01f, 0.0f, 1.0f))
                    {
                        lash->set_sheen_scale(sheenScale);
                    }
                    float tipTaper = lash->get_tip_taper();
                    if (ImGui::DragFloat("Tip Taper", &tipTaper, 0.01f, 0.0f, 1.0f))
                    {
                        lash->set_tip_taper(tipTaper);
                    }
                    float minPixelWidth = lash->get_min_pixel_width();
                    if (ImGui::DragFloat("Min Pixel Width", &minPixelWidth, 0.05f, 0.1f, 4.0f))
                    {
                        lash->set_min_pixel_width(minPixelWidth);
                    }
                }
            }
            if (model->get_material(i)->get_type() == IMaterial::Type::HAIR_STR_TYPE)
            {
                HairMaterial* mat = static_cast<HairMaterial*>(model->get_material(i));
                // ImGui UI code

                bool usePigments = mat->use_pigmentation();
                if (ImGui::Checkbox("Use pigments", &usePigments))
                {
                    mat->use_pigmentation(usePigments);
                }
                if (usePigments)
                {
                    float eu = mat->get_eumelanine();
                    if (ImGui::DragFloat("Eumelanine", &eu, 0.01f, 0.0f, 2.0f))
                    {
                        mat->set_eumelanine(eu);
                    }
                    float ph = mat->get_pheomelanine();
                    if (ImGui::DragFloat("Pheomelanine", &ph, 0.01f, 0.0f, 2.0f))
                    {
                        mat->set_pheomelanine(ph);
                    }
                } else
                {
                    Vec3 sigma = mat->get_absorption();
                    if (ImGui::DragFloat3("Sigma A", (float*)&sigma, 0.1, 0.0, 2.0))
                    {
                        mat->set_absoption(sigma);
                    };
                }
                float roughness = mat->get_roughness();
                if (ImGui::DragFloat("Roughness (deg)", &roughness, 0.1f, 5.0f, 10.0f))
                {
                    mat->set_roughness(roughness); // Update roughness
                }
                float azroughness = mat->get_azimuthal_roughness();
                if (ImGui::DragFloat("Az. Roughness (0-1)", &azroughness, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_azimuthal_roughness(azroughness); // Update roughness
                }

                float thickness = mat->get_thickness();
                if (ImGui::DragFloat("Thickness", &thickness, 0.0001f, 0.0f, 1.0f))
                {
                    mat->set_thickness(thickness);
                }

                bool r = mat->get_R();
                if (ImGui::Checkbox("Reflection (R)", &r))
                {
                    mat->set_R(r);
                }
                float rPower = mat->get_Rpower();
                if (ImGui::DragFloat("Reflection Power (R)", &rPower, 0.1f, 0.0f, 10.0f))
                {
                    mat->set_Rpower(rPower); // Update reflection power
                }

                bool tt = mat->get_TT();
                if (ImGui::Checkbox("Transmitance (TT)", &tt))
                {
                    mat->set_TT(tt); // Update transmittance
                }

                float ttPower = mat->get_TTpower();
                if (ImGui::DragFloat("Transmitance Power (TT)", &ttPower, 0.1f, 0.0f, 10.0f))
                {
                    mat->set_TTpower(ttPower); // Update transmittance power
                }

                bool trt = mat->get_TRT();
                if (ImGui::Checkbox("Second Reflection (TRT)", &trt))
                {
                    mat->set_TRT(trt); // Update second reflection
                }

                float trtPower = mat->get_TRTpower();
                if (ImGui::DragFloat("Second Reflection Power (TRT)", &trtPower, 0.1f, 0.0f, 20.0f))
                {
                    mat->set_TRTpower(trtPower); // Update second reflection power
                }

                float shift = mat->get_shift();
                if (ImGui::DragFloat("Shift (deg)", &shift, 0.1f, 1.0f, 20.0f))
                {
                    mat->set_shift(-shift); // Update shift
                }

                float ior = mat->get_ior();
                if (ImGui::DragFloat("Index of Refraction (IOR)", &ior, 0.01f, 1.0f, 2.0f))
                {
                    mat->set_ior(ior); // Update index of refraction
                }
                float dens = mat->get_density();
                if (ImGui::DragFloat("Density", &dens, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_density(dens);
                }
                bool scatter = mat->enable_scattering();
                if (ImGui::Checkbox("Enable Scattering", &scatter))
                {
                    mat->enable_scattering(scatter);
                }
            }
            if (model->get_material(i)->get_type() == IMaterial::Type::HAIR_STR_DISNEY_TYPE)
            {
                HairDisneyMaterial* mat = static_cast<HairDisneyMaterial*>(model->get_material(i));
                // ImGui UI code

                Vec3 Rcolor = mat->get_R_color();
                if (ImGui::ColorEdit3("R Color", (float*)&Rcolor))
                {
                    mat->set_R_color(Rcolor);
                };
                Vec3 TTcolor = mat->get_TT_color();
                if (ImGui::ColorEdit3("TT Color", (float*)&TTcolor))
                {
                    mat->set_TT_color(TTcolor);
                };
                Vec3 TRTcolor = mat->get_TRT_color();
                if (ImGui::ColorEdit3("TRT Color", (float*)&TRTcolor))
                {
                    mat->set_TRT_color(TRTcolor);
                };

                float roughness = mat->get_roughness();
                if (ImGui::DragFloat("Roughness", &roughness, 0.05f, 0.0f, 2.0f))
                {
                    mat->set_roughness(roughness); // Update roughness
                }
                float azroughness = mat->get_azimuthal_roughness();
                if (ImGui::DragFloat("Az. Roughness (0-1)", &azroughness, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_azimuthal_roughness(azroughness); // Update roughness
                }

                float thickness = mat->get_thickness();
                if (ImGui::DragFloat("Thickness", &thickness, 0.0001f, 0.0f, 1.0f))
                {
                    mat->set_thickness(thickness);
                }

                bool r = mat->get_R();
                if (ImGui::Checkbox("Reflection (R)", &r))
                {
                    mat->set_R(r);
                }
                float rPower = mat->get_R_intensity();
                if (ImGui::DragFloat("Reflection Power (R)", &rPower, 0.1f, 0.0f, 10.0f))
                {
                    mat->set_R_intensity(rPower); // Update reflection power
                }

                bool tt = mat->get_TT();
                if (ImGui::Checkbox("Transmitance (TT)", &tt))
                {
                    mat->set_TT(tt); // Update transmittance
                }

                float ttPower = mat->get_TT_intensity();
                if (ImGui::DragFloat("Transmitance Power (TT)", &ttPower, 0.1f, 0.0f, 10.0f))
                {
                    mat->set_TT_intensity(ttPower); // Update transmittance power
                }

                bool trt = mat->get_TRT();
                if (ImGui::Checkbox("Second Reflection (TRT)", &trt))
                {
                    mat->set_TRT(trt); // Update second reflection
                }

                float trtPower = mat->get_TRT_intensity();
                if (ImGui::DragFloat("Second Reflection Power (TRT)", &trtPower, 0.1f, 0.0f, 20.0f))
                {
                    mat->set_TRT_intensity(trtPower); // Update second reflection power
                }

                float gp = mat->get_glints_intensity();
                if (ImGui::DragFloat("Glints Power", &gp, 0.1f, 0.0f, 20.0f))
                {
                    mat->set_glints_intensity(gp);
                }

                float shift = mat->get_shift();
                if (ImGui::DragFloat("Shift (deg)", &shift, 0.1f, 1.0f, 20.0f))
                {
                    mat->set_shift(-shift); // Update shift
                }

                float ior = mat->get_ior();
                if (ImGui::DragFloat("Index of Refraction (IOR)", &ior, 0.01f, 1.0f, 2.0f))
                {
                    mat->set_ior(ior); // Update index of refraction
                }
                float dens = mat->get_density();
                if (ImGui::DragFloat("Density", &dens, 0.01f, 0.0f, 1.0f))
                {
                    mat->set_density(dens);
                }
                bool scatter = mat->enable_scattering();
                if (ImGui::Checkbox("Enable Scattering", &scatter))
                {
                    mat->enable_scattering(scatter);
                }
            }

            if (model->get_material(i)->get_type() == IMaterial::Type::UNLIT_TYPE)
            {
                UnlitMaterial* mat    = static_cast<UnlitMaterial*>(model->get_material(i));
                Vec3           albedo = mat->get_color();
                if (ImGui::ColorEdit3("Color", (float*)&albedo))
                {
                    mat->set_color(Vec4{albedo, mat->get_color().a});
                };

                float opacity = mat->get_color().a;
                if (ImGui::DragFloat("Opacity", &opacity, 0.05f, 0.0f, 1.0f))
                {
                    mat->set_color(Vec4{Vec3(mat->get_color()), opacity});
                }

                ImGui::Separator();
                float tile_u = mat->get_tile().x;
                float tile_v = mat->get_tile().y;
                if (ImGui::DragFloat("Tile U", &tile_u, 0.5f, -100.0f, 100.0f))
                {
                    mat->set_tile({tile_u, mat->get_tile().y});
                }
                if (ImGui::DragFloat("Tile V", &tile_v, 0.5f, -100.0f, 100.0f))
                {
                    mat->set_tile({mat->get_tile().x, tile_v});
                }
            }
            if (model->get_material(i)->get_type() == IMaterial::Type::PHONG_TYPE)
            {
                // TO DO...
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    if (m_object->get_type() == ObjectType::LIGHT)
    {
        ImGui::SeparatorText("Light");

        Light* light = static_cast<Light*>(m_object);

        if (light->get_light_type() == LightType::DIRECTIONAL)
        {
            DirectionalLight* dirL   = static_cast<DirectionalLight*>(light);
            float             dir[3] = {dirL->get_direction().x, dirL->get_direction().y, dirL->get_direction().z};
            if (ImGui::DragFloat3("Direction", dir, 0.1f))
            {
                static_cast<DirectionalLight*>(light)->set_direction(Vec3(dir[0], dir[1], dir[2]));
            };
        }

        float intensity = light->get_intensity();
        if (ImGui::DragFloat("Intensity", &intensity, 0.005f, 0.0f, 10.0f))
            light->set_intensity(intensity);
        Vec3 color = light->get_color();
        if (ImGui::ColorEdit3("Color", (float*)&color))
        {
            light->set_color(color);
        };

        if (light->get_light_type() == LightType::POINT)
        {
            float att = static_cast<PointLight*>(light)->get_area_of_effect();
            if (ImGui::DragFloat("Area of Influence", &att, 0.005f, 0.0f, 50.0f))
                static_cast<PointLight*>(light)->set_area_of_effect(att);
        }
        bool castShadows = light->get_cast_shadows();

        if (ImGui::Checkbox("Cast Shadows", &castShadows))
        {
            light->set_cast_shadows(castShadows);
        };
        if (castShadows)
        {
            ImGui::Spacing();
            const char* shadowTypes[] = {"CLASSIC", "VSM", "RAYTRACED"};
            int         currentShadow = static_cast<int>(light->get_shadow_type());
            if (ImGui::Combo("Shadow Type", &currentShadow, shadowTypes, IM_ARRAYSIZE(shadowTypes)))
            {
                switch (currentShadow)
                {
                case 0:
                    light->set_shadow_type(ShadowType::BASIC_SHADOW);
                    break;
                case 1:
                    light->set_shadow_type(ShadowType::VSM_SHADOW);
                    break;
                case 2:
                    light->set_shadow_type(ShadowType::RAYTRACED_SHADOW);
                    break;
                }
            }
            ImGui::Separator();
            ImGui::Spacing();
            ImGui::Text("Advanced Shadow Settings:");
            if (currentShadow == 0)
            {
                float shadowFov = light->get_shadow_fov();
                if (ImGui::DragFloat("FOV", &shadowFov, 1.0f, 0.0f, 160.0f))
                    light->set_shadow_fov(shadowFov);
                float position[3] = {light->get_shadow_target().x, light->get_shadow_target().y, light->get_shadow_target().z};
                if (ImGui::DragFloat3("Target", position, 0.1f))
                {
                    light->set_shadow_target(Vec3(position[0], position[1], position[2]));
                };
                float shadowNear = light->get_shadow_near();
                if (ImGui::DragFloat("Near Plane", &shadowNear, 0.005f, 0.0f, 10.0f))
                    light->set_shadow_near(shadowNear);
                float shadowFar = light->get_shadow_far();
                if (ImGui::DragFloat("Far Plane", &shadowFar, 1.0f, 10.0f, 1000.0f))
                    light->set_shadow_far(shadowFar);
                float bias = light->get_shadow_bias();
                if (ImGui::DragFloat("Bias", &bias, 0.0001f, 0.0f, 1.0f))
                    light->set_shadow_bias(bias);
                int kernel = light->get_shadow_softness();
                if (ImGui::DragInt("Softness", &kernel, 2, 3, 15))
                    light->set_shadow_softness(kernel);

                float kernelRad = light->get_shadow_kernel_radius();
                if (ImGui::DragFloat("Softness Magnifier", &kernelRad, 0.1f, 1.0f, 100.0f))
                    light->set_shadow_kernel_radius(kernelRad);
            }
            if (currentShadow == 1)
            {
                float shadowFov = light->get_shadow_fov();
                if (ImGui::DragFloat("FOV", &shadowFov, 1.0f, 0.0f, 160.0f))
                    light->set_shadow_fov(shadowFov);
                float position[3] = {light->get_shadow_target().x, light->get_shadow_target().y, light->get_shadow_target().z};
                if (ImGui::DragFloat3("Target", position, 0.1f))
                {
                    light->set_shadow_target(Vec3(position[0], position[1], position[2]));
                };
                float bleeding = light->get_shadow_bleeding();
                if (ImGui::DragFloat("Bleeding", &bleeding, 0.001f, 0.0f, 1.0f))
                    light->set_shadow_bleeding(bleeding);
                int kernel = light->get_shadow_softness();
                if (ImGui::DragInt("Softness", &kernel, 2, 3, 15))
                    light->set_shadow_softness(kernel);

                float kernelRad = light->get_shadow_kernel_radius();
                if (ImGui::DragFloat("Softness Magnifier", &kernelRad, 0.1f, 1.0f, 100.0f))
                    light->set_shadow_kernel_radius(kernelRad);
            }
            if (currentShadow == 2)
            {
                float area = light->get_area();
                if (ImGui::DragFloat("Area", &area, 0.05f, 0.0f, 5.0f))
                    light->set_area(area);
                int samples = light->get_shadow_ray_samples();
                if (ImGui::DragInt("Ray samples", &samples, 1, 0, 16))
                    light->set_shadow_ray_samples(samples);
            }
        }
    }
    if (m_object->get_type() == ObjectType::CAMERA)
    {
        ImGui::SeparatorText("Camera");

        Camera* cam     = static_cast<Camera*>(m_object);
        float   _far    = cam->get_far();
        float   _near   = cam->get_near();
        float   fov     = cam->get_field_of_view();
        bool    culling = cam->get_frustrum_culling();

        if (ImGui::DragFloat("Near", &_near, 0.05f, 0.0f, 10.0))
            cam->set_near(_near);
        if (ImGui::DragFloat("Far", &_far, 0.1f, 0.0f, 9999.0f))
            cam->set_far(_far);
        if (ImGui::DragFloat("Field of view", &fov, 0.1f, 0.0f, 160.0f))
            cam->set_field_of_view(fov);
        if (ImGui::Checkbox("Frustum Culling", &culling))
            cam->enable_frustrum_culling(culling);
    }
}
void ControllerWidget::render() {
    if (!m_controller)
        return;
    ImGui::SeparatorText("Controller");

    float speed = m_controller->get_speed();
    if (ImGui::DragFloat("Speed", &speed, 0.05f, 0.0f, 100.0))
        m_controller->set_speed(speed);
    float sensitivity = m_controller->get_mouse_sensitivity();
    if (ImGui::DragFloat("Sensitivity", &sensitivity, 0.05f, 0.0f, 100.0))
        m_controller->set_mouse_sensitivity(sensitivity);
    ImGui::Spacing();
    const char* controllerType[] = {
        "WASD",
        "ORBITAL",
    };
    int currentType = static_cast<int>(m_controller->get_type());
    if (ImGui::Combo("Type", &currentType, controllerType, IM_ARRAYSIZE(controllerType)))
    {
        switch (currentType)
        {
        case 0:
            m_controller->set_type(ControllerMovementType::WASD);
            break;
        case 1:
            m_controller->set_type(ControllerMovementType::ORBITAL);
            break;
        }
    }

    // float position[3] = {m_object->get_position().x, m_object->get_position().y, m_object->get_position().z};
    // if (ImGui::DragFloat3("Position", position, 0.1f))
    // {
    //     m_object->set_position(Vec3(position[0], position[1], position[2]));
    // };
}
} // namespace Tools

VULKAN_ENGINE_NAMESPACE_END
