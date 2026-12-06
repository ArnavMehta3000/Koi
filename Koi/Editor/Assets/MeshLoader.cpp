#include "Koi/Editor/Assets/MeshLoader.h"
#include "Koi/Editor/Assets/TangentGenerator.h"
#include "Koi/Engine/Assets/AssetData.h"
#include "Koi/Engine/Core/Assert.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/IO/VirtualFileSystem.h"
#include "Koi/Engine/Logging/Logger.h"
#include <fastgltf/core.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/types.hpp>
#define STB_IMAGE_IMPLEMENTATION
#include "Koi/Engine/Math/Math.h"
#include "stb_image.h"
#include <algorithm>
#include <cstring>
#include <format>
#include <stdexcept>

namespace koi::editor
{
	namespace
	{
		// fastgltf stores matrices column-major (column-vector convention, v' = M * v);
		// SimpleMath stores them row-major (row-vector convention, v' = v * M). The transpose
		// and the storage-order difference cancel out, so the raw floats copy straight across
		Matrix ToMatrix(const fastgltf::math::fmat4x4& m)
		{
			Matrix out;
			std::memcpy(&out, m.data(), sizeof(f32) * 16);
			return out;
		}

		struct Loader
		{
			fastgltf::Asset* Asset = nullptr;
			fs::path BasePath;
			fs::path SourcePath;                // the glTF itself; used to key images embedded inside it
			std::string VirtualPath;            // the glTF's VFS path
			std::string VirtualBase;            // ...and its parent, for keying sibling image files
			bool DecodeEmbeddedImages = false;  // import only: the runtime reads extracted files instead

			// glTF image index -> index into ModelAsset::Images
			std::unordered_map<u32, u32> LoadedImages;

			std::vector<i32>              JointOfNode;  // glTF node -> skeleton joint, -1 when it isn't one
			std::vector<std::vector<u32>> SkinBones;    // glTF skin -> its joints as ModelAsset::Bones indices

			std::unique_ptr<ModelAsset> BuildModelAsset();
			void LoadSkeleton(ModelAsset& model);
			void AddJoint(ModelAsset& model, size_t node, i32 parent, const std::vector<u8>& keep);
			void LoadAnimations(ModelAsset& model);
			void LoadMeshes(ModelAsset& model);
			void AppendMesh(ModelAsset& model, fastgltf::Mesh& gltfMesh, const Matrix& nodeWorld, size_t nodeIndex);
			void LoadMaterials(ModelAsset& model);
			u32 LoadTexture(ModelAsset& model, u32 textureIndex);
		};
	}

	std::unique_ptr<ModelAsset> MeshLoader::Load(const fs::path& modelPath, bool decodeEmbeddedImages)
	{
		ZoneScoped;

		fs::path path;
		std::error_code ec;
		if (modelPath.is_absolute() && fs::exists(modelPath, ec))
		{
			path = modelPath;  // a file being imported from anywhere on disk
		}
		else if (std::optional<fs::path> resolveResult = VirtualFileSystem::Get().TryResolveToDisk(modelPath.string()))
		{
			path = *resolveResult;
		}
		else
		{
			KOI_LOG(Import, Error, "Failed to resolve path: {}", modelPath.string().c_str());
			return nullptr;
		}

		KOI_LOG(Import, Debug, "Loading mesh: {}", path.string().c_str());

		fastgltf::Parser parser(fastgltf::Extensions::KHR_materials_variants
			| fastgltf::Extensions::KHR_texture_transform
			| fastgltf::Extensions::KHR_mesh_quantization);

		auto data = fastgltf::GltfDataBuffer::FromPath(path);
		if (data.error() != fastgltf::Error::None)
		{
			KOI_LOG(Import, Error, "fastgltf: failed to read file: {}", fastgltf::getErrorMessage(data.error()));
			return nullptr;
		}

		const std::string virtualPath = modelPath.generic_string();
		const size_t       lastSlash   = virtualPath.find_last_of('/');

		Loader loader
		{
			.BasePath    = path.parent_path(),
			.SourcePath  = path,
			.VirtualPath = virtualPath,
			.VirtualBase = lastSlash == std::string::npos ? virtualPath : virtualPath.substr(0, lastSlash),
			.DecodeEmbeddedImages = decodeEmbeddedImages,
		};

		// Deliberately no LoadExternalImages: it would pull URI-referenced images into memory as
		// embedded blobs, and then two models sharing a texture file could no longer be recognised
		// as the same asset. External images stay as URIs and are decoded by the texture AssetCache.
		constexpr fastgltf::Options options = fastgltf::Options::LoadExternalBuffers
			| fastgltf::Options::GenerateMeshIndices;

		auto loadResult = parser.loadGltf(data.get(), loader.BasePath, options);
		if (!loadResult)
		{
			KOI_LOG(Import, Error, "fastgltf: failed to load file: {}", fastgltf::getErrorMessage(loadResult.error()).data());
			return nullptr;
		}

		loader.Asset = &loadResult.get();
		std::unique_ptr<ModelAsset> model = loader.BuildModelAsset();

		model->SourcePath = path.string();

		KOI_LOG(Import, Debug, "Loaded mesh '{}': {} mesh(es), {} material(s), {} image(s), {} joint(s), {} animation(s)",
			path.filename().string(), model->Meshes.size(), model->Materials.size(), model->Images.size(),
			model->Joints.size(), model->Animations.size());

		return model;
	}

	std::unique_ptr<ModelAsset>Loader::BuildModelAsset()
	{
		ZoneScoped;
		auto model = std::make_unique<ModelAsset>();

		LoadMaterials(*model);
		LoadSkeleton(*model);
		LoadMeshes(*model);
		if (!model->Joints.empty())
		{
			LoadAnimations(*model);
		}
		// Todo create samplers

		return model;
	}

	void Loader::LoadSkeleton(ModelAsset& model)
	{
		ZoneScoped;
		if (Asset->skins.empty() && Asset->animations.empty()) return;

		const size_t nodeCount = Asset->nodes.size();
		std::vector<i64> parent(nodeCount, -1);
		for (size_t n = 0; n < nodeCount; ++n)
		{
			for (const size_t child : Asset->nodes[n].children)
			{
				if (child < nodeCount) parent[child] = static_cast<i64>(n);
			}
		}

		// Joints, animated nodes and nodes holding a mesh, plus every node above them
		std::vector<u8> keep(nodeCount, 0);
		const auto Keep = [&](size_t node)
		{
			if (node >= nodeCount) return;
			for (i64 at = static_cast<i64>(node); at >= 0 && !keep[static_cast<size_t>(at)]; at = parent[static_cast<size_t>(at)])
			{
				keep[static_cast<size_t>(at)] = 1;
			}
		};

		for (const fastgltf::Skin& skin : Asset->skins)  // For each skin in asset
		{
			for (const size_t joint : skin.joints)
			{
				Keep(joint);
			}
		}
		for (const fastgltf::Animation& animation : Asset->animations)  // For each animation in asset
		{
			for (const fastgltf::AnimationChannel& channel : animation.channels)
			{
				if (channel.nodeIndex)
					Keep(*channel.nodeIndex);
			}
		}

		for (size_t n = 0; n < nodeCount; ++n)
		{
			if (Asset->nodes[n].meshIndex)
				Keep(n);
		}

		JointOfNode.assign(nodeCount, -1);
		for (size_t n = 0; n < nodeCount; ++n)
		{
			if (parent[n] < 0 && keep[n])
				AddJoint(model, n, -1, keep);
		}

		SkinBones.resize(Asset->skins.size());
		for (size_t s = 0; s < Asset->skins.size(); ++s)
		{
			const fastgltf::Skin& skin = Asset->skins[s];

			std::vector<Matrix> inverseBinds(skin.joints.size(), Matrix::Identity);
			if (skin.inverseBindMatrices)
			{
				fastgltf::iterateAccessorWithIndex<fastgltf::math::fmat4x4>(*Asset, Asset->accessors[*skin.inverseBindMatrices],
					[&](const fastgltf::math::fmat4x4& m, std::size_t i)
					{
						if (i < inverseBinds.size()) inverseBinds[i] = ToMatrix(m);
					});
			}

			for (size_t j = 0; j < skin.joints.size(); ++j)
			{
				const i32 joint = skin.joints[j] < nodeCount ? JointOfNode[skin.joints[j]] : -1;
				SkinBones[s].push_back(static_cast<u32>(model.Bones.size()));
				model.Bones.push_back({ .InverseBind = inverseBinds[j], .Joint = static_cast<u32>(std::max(joint, 0)) });
			}
		}

		KOI_LOG(Import, Debug, "Skeleton: {} joint(s), {} bone(s) from {} skin(s)", model.Joints.size(), model.Bones.size(), Asset->skins.size());
	}

	// Preorder, so every parent lands before its children
	void Loader::AddJoint(ModelAsset& model, size_t node, i32 parent, const std::vector<u8>& keep)
	{
		const fastgltf::Node& gltfNode = Asset->nodes[node];
		const i32 index = static_cast<i32>(model.Joints.size());
		JointOfNode[node] = index;

		ImportJoint& joint = model.Joints.emplace_back();
		joint.Name   = gltfNode.name.empty() ? std::format("Joint_{}", node) : std::string(gltfNode.name);
		joint.Parent = parent;

		fastgltf::math::nvec3 translation(0.0f), scale(1.0f);
		fastgltf::math::nquat rotation(0.0f, 0.0f, 0.0f, 1.0f);
		if (const auto* trs = std::get_if<fastgltf::TRS>(&gltfNode.transform))
		{
			translation = trs->translation;
			rotation    = trs->rotation;
			scale       = trs->scale;
		}
		else
		{
			fastgltf::math::decomposeTransformMatrix(std::get<fastgltf::math::nmat4x4>(gltfNode.transform), scale, rotation, translation);
		}

		joint.Translation = Vector3(translation[0], translation[1], translation[2]);
		joint.Rotation    = math::SafeNormalize(Quaternion(rotation[0], rotation[1], rotation[2], rotation[3]));
		joint.Scale       = Vector3(scale[0], scale[1], scale[2]);

		for (const size_t child : gltfNode.children)
		{
			if (child < keep.size() && keep[child]) AddJoint(model, child, index, keep);
		}
	}

	void Loader::LoadAnimations(ModelAsset& model)
	{
		ZoneScoped;

		for (size_t a = 0; a < Asset->animations.size(); ++a)
		{
			const fastgltf::Animation& gltfAnimation = Asset->animations[a];

			ImportAnimation animation;
			animation.Name = gltfAnimation.name.empty() ? std::format("Animation_{}", a) : std::string(gltfAnimation.name);

			u32 skipped = 0;
			for (const fastgltf::AnimationChannel& channel : gltfAnimation.channels)
			{
				const bool targetsJoint = channel.nodeIndex && *channel.nodeIndex < JointOfNode.size() && JointOfNode[*channel.nodeIndex] >= 0;
				if (!targetsJoint || channel.samplerIndex >= gltfAnimation.samplers.size() || channel.path == fastgltf::AnimationPath::Weights)
				{
					++skipped;
					continue;
				}

				const fastgltf::AnimationSampler& sampler = gltfAnimation.samplers[channel.samplerIndex];

				ImportChannel out;
				out.Joint = static_cast<u32>(JointOfNode[*channel.nodeIndex]);
				switch (channel.path)
				{
					case fastgltf::AnimationPath::Rotation: out.Path = AnimationPath::Rotation;    break;
					case fastgltf::AnimationPath::Scale:    out.Path = AnimationPath::Scale;       break;
					default:                                out.Path = AnimationPath::Translation; break;
						// [TODO]: Handle fastgltf::AnimationPath::Weights ?
				}
				switch (sampler.interpolation)
				{
					case fastgltf::AnimationInterpolation::Step:        out.Interpolation = AnimationInterpolation::Step;        break;
					case fastgltf::AnimationInterpolation::CubicSpline: out.Interpolation = AnimationInterpolation::CubicSpline; break;
					default:                                            out.Interpolation = AnimationInterpolation::Linear;      break;
				}

				fastgltf::iterateAccessor<f32>(*Asset, Asset->accessors[sampler.inputAccessor], [&](f32 t) { out.Times.push_back(t); });

				const fastgltf::Accessor& values = Asset->accessors[sampler.outputAccessor];
				const size_t components = out.Path == AnimationPath::Rotation ? 4 : 3;
				if (components == 4)
				{
					fastgltf::iterateAccessor<fastgltf::math::fvec4>(*Asset, values,
						[&](const fastgltf::math::fvec4& v) { out.Values.insert(out.Values.end(), { v[0], v[1], v[2], v[3] }); });
				}
				else
				{
					fastgltf::iterateAccessor<fastgltf::math::fvec3>(*Asset, values,
						[&](const fastgltf::math::fvec3& v) { out.Values.insert(out.Values.end(), { v[0], v[1], v[2] }); });
				}

				const size_t perKey = out.Interpolation == AnimationInterpolation::CubicSpline ? 3 : 1;
				if (out.Times.empty() || out.Values.size() != out.Times.size() * components * perKey)
				{
					++skipped;
					continue;
				}

				animation.Duration = std::max(animation.Duration, out.Times.back());
				animation.Channels.push_back(std::move(out));
			}

			if (skipped > 0)
			{
				KOI_LOG(Import, Warn, "Animation '{}': left out {} channel(s) that animate morph weights or have broken keys", animation.Name, skipped);
			}
			if (!animation.Channels.empty())
			{
				model.Animations.push_back(std::move(animation));
			}
		}
	}

	void Loader::LoadMeshes(ModelAsset& model)
	{
		ZoneScoped;

		if (!Asset->scenes.empty())
		{
			const size_t sceneIndex = Asset->defaultScene.value_or(0);
			fastgltf::iterateSceneNodes(*Asset, sceneIndex, fastgltf::math::fmat4x4(),
				[&](fastgltf::Node& node, const fastgltf::math::fmat4x4& worldMatrix)
				{
					if (!node.meshIndex.has_value()) return;
					const size_t nodeIndex = static_cast<size_t>(&node - Asset->nodes.data());
					AppendMesh(model, Asset->meshes[*node.meshIndex], ToMatrix(worldMatrix), nodeIndex);
				});
		}
		else
		{
			KOI_LOG(Import, Warn, "glTF has no scenes, emitting all meshes without node transforms");
			for (fastgltf::Mesh& gltfMesh : Asset->meshes)
			{
				AppendMesh(model, gltfMesh, Matrix::Identity, Asset->nodes.size());
			}
		}
	}

	void Loader::AppendMesh(ModelAsset& model, fastgltf::Mesh& gltfMesh, const Matrix& nodeWorld, size_t nodeIndex)
	{
		ZoneScoped;
		Mesh mesh;
		mesh.Name = gltfMesh.name;

		// A skinned mesh is already where its joints pose it, so its own node transform is ignored
		const fastgltf::Node* node   = nodeIndex < Asset->nodes.size() ? &Asset->nodes[nodeIndex] : nullptr;
		const bool  skeletal         = !model.Joints.empty();
		const bool  skinned          = skeletal && node && node->skinIndex && *node->skinIndex < SkinBones.size();
		const Matrix worldXform      = skinned ? Matrix::Identity : nodeWorld;

		// Normals use the inverse-transpose so non-uniform scale does not shear them
		// A mirroring transform (negative determinant) flips tangent-space handedness
		const Matrix normalXform    = worldXform.Invert().Transpose();
		const f32    handednessFlip = worldXform.Determinant() < 0.0f ? -1.0f : 1.0f;

		// Parts of a skeletal model without a skin ride their own node as one bone
		u32 rigidBone = ~0u;
		const auto RigidBone = [&]
		{
			if (rigidBone == ~0u)
			{
				const i32 joint = node ? JointOfNode[nodeIndex] : 0;
				rigidBone = static_cast<u32>(model.Bones.size());
				model.Bones.push_back(ImportBone
				{
					.InverseBind = math::IsSingular(worldXform) ? Matrix::Identity : worldXform.Invert(),
					.Joint       = static_cast<u32>(std::max(joint, 0))
				});
			}
			return rigidBone;
		};

		std::vector<Vertex>     allVertices;
		std::vector<SkinVertex> allSkin;
		std::vector<u32>        allIndices;

		for (fastgltf::Primitive& primitive : gltfMesh.primitives)
		{
			SubMesh sub;
			sub.VertexOffset  = static_cast<u32>(allVertices.size());
			sub.IndexOffset   = static_cast<u32>(allIndices.size());
			sub.MaterialIndex = static_cast<i32>(primitive.materialIndex.value_or(-1));

			auto posAccessor = primitive.findAttribute("POSITION");
			if (posAccessor == primitive.attributes.end())
			{
				KOI_LOG(Import, Warn, "Primitive in mesh '{}' has no POSITION attribute, skipping", mesh.Name);
				continue;
			}

			fastgltf::Accessor& posAcc = Asset->accessors[posAccessor->accessorIndex];
			const u32 sourceCount = static_cast<u32>(posAcc.count);

			std::vector<Vertex>     vertices(sourceCount);
			std::vector<SkinVertex> skin;
			std::vector<u32>        indices;

			fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(*Asset, posAcc,
				[&](const fastgltf::math::fvec3& pos, std::size_t i)
				{
					vertices[i].Position = Vector3(pos.x(), pos.y(), pos.z());
				});

			bool hasNormals = false;
			if (auto normAttr = primitive.findAttribute("NORMAL"); normAttr != primitive.attributes.end())
			{
				fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(*Asset, Asset->accessors[normAttr->accessorIndex],
					[&](const fastgltf::math::fvec3& n, std::size_t i)
					{
						vertices[i].Normal = Vector3(n.x(), n.y(), n.z());
					});
				hasNormals = true;
			}

			bool hasUVs = false;
			if (auto uvAttr = primitive.findAttribute("TEXCOORD_0"); uvAttr != primitive.attributes.end())
			{
				fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec2>(*Asset, Asset->accessors[uvAttr->accessorIndex],
					[&](const fastgltf::math::fvec2& uv, std::size_t i)
					{
						vertices[i].UV = Vector2(uv.x(), uv.y());
					});
				hasUVs = true;
			}

			bool hasTangent = false;
			if (auto tanAttr = primitive.findAttribute("TANGENT"); tanAttr != primitive.attributes.end())
			{
				fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec4>(*Asset, Asset->accessors[tanAttr->accessorIndex],
					[&](const fastgltf::math::fvec4& t, std::size_t i)
					{
						vertices[i].Tangent = Vector4(t.x(), t.y(), t.z(), t.w());
					});
				hasTangent = true;
			}

			if (skeletal)
			{
				const auto jointsAttr  = primitive.findAttribute("JOINTS_0");
				const auto weightsAttr = primitive.findAttribute("WEIGHTS_0");
				if (skinned && jointsAttr != primitive.attributes.end() && weightsAttr != primitive.attributes.end())
				{
					const std::vector<u32>& bones = SkinBones[*node->skinIndex];
					skin.resize(sourceCount);

					fastgltf::iterateAccessorWithIndex<fastgltf::math::u32vec4>(*Asset, Asset->accessors[jointsAttr->accessorIndex],
						[&](const fastgltf::math::u32vec4& j, std::size_t i)
						{
							const auto bone = [&](size_t k) { return j[k] < bones.size() ? bones[j[k]] : 0u; };
							skin[i].Joints01 = bone(0) | (bone(1) << 16);
							skin[i].Joints23 = bone(2) | (bone(3) << 16);
						});
					fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec4>(*Asset, Asset->accessors[weightsAttr->accessorIndex],
						[&](const fastgltf::math::fvec4& w, std::size_t i)
						{
							const f32 sum = w[0] + w[1] + w[2] + w[3];
							skin[i].Weights = sum > 0.0f ? Vector4(w[0], w[1], w[2], w[3]) / sum : Vector4(1.0f, 0.0f, 0.0f, 0.0f);
						});

					if (primitive.findAttribute("JOINTS_1") != primitive.attributes.end())
					{
						KOI_LOG(Import, Warn, "Mesh '{}' has more than 4 joint influences per vertex, only the first 4 are kept", mesh.Name);
					}
				}
				else
				{
					if (skinned)
					{
						KOI_LOG(Import, Warn, "Mesh '{}' has a skin but no JOINTS_0/WEIGHTS_0, so it follows its node rigidly", mesh.Name);
					}
					const u32 bone = RigidBone();
					skin.assign(sourceCount, SkinVertex{ .Weights = Vector4(1.0f, 0.0f, 0.0f, 0.0f), .Joints01 = bone, .Joints23 = 0 });
				}
			}

			if (primitive.indicesAccessor.has_value())
			{
				fastgltf::Accessor& idxAcc = Asset->accessors[*primitive.indicesAccessor];
				indices.reserve(idxAcc.count);
				fastgltf::iterateAccessor<u32>(*Asset, idxAcc, [&](u32 idx) { indices.push_back(idx); });
			}
			else
			{
				indices.resize(sourceCount);
				for (u32 i = 0; i < sourceCount; ++i) indices[i] = i;
			}

			const bool triangles = primitive.type == fastgltf::PrimitiveType::Triangles && indices.size() % 3 == 0
				&& std::ranges::all_of(indices, [&](u32 i) { return i < sourceCount; });

			// glTF wants flat normals when none are given, so every triangle gets corners of its own
			if (!hasNormals && triangles)
			{
				std::vector<Vertex>     flat;
				std::vector<SkinVertex> flatSkin;
				flat.reserve(indices.size());
				flatSkin.reserve(skin.empty() ? 0 : indices.size());

				for (size_t t = 0; t < indices.size(); t += 3)
				{
					Vertex a = vertices[indices[t]], b = vertices[indices[t + 1]], c = vertices[indices[t + 2]];
					Vector3 normal = (b.Position - a.Position).Cross(c.Position - a.Position);
					normal.Normalize();
					a.Normal = b.Normal = c.Normal = normal;
					flat.insert(flat.end(), { a, b, c });

					if (!skin.empty())
					{
						flatSkin.insert(flatSkin.end(), { skin[indices[t]], skin[indices[t + 1]], skin[indices[t + 2]] });
					}
				}

				vertices = std::move(flat);
				skin     = std::move(flatSkin);
				for (u32 i = 0; i < indices.size(); ++i) indices[i] = i;
				hasNormals = true;
			}
			else if (!hasNormals)
			{
				KOI_LOG(Import, Warn, "Primitive in mesh '{}' has no NORMAL attribute and isn't plain triangles, so it goes unlit", mesh.Name);
			}

			if (!hasTangent)
			{
				// w == 0 marks a placeholder
				for (Vertex& v : vertices) v.Tangent = Vector4(1.0f, 0.0f, 0.0f, 0.0f);

				if (triangles && hasNormals && hasUVs
					&& !TangentGenerator::Generate(vertices, indices, skin.empty() ? nullptr : &skin))
				{
					KOI_LOG(Import, Warn, "Couldn't generate tangents for a primitive of mesh '{}'", mesh.Name);
				}
			}

			// Bake this node's world transform into the vertices
			for (Vertex& v : vertices)
			{
				v.Position = Vector3::Transform(v.Position, worldXform);

				Vector3 normal = Vector3::TransformNormal(v.Normal, normalXform);
				normal.Normalize();
				v.Normal = normal;

				Vector3 tangent = Vector3::TransformNormal(Vector3(v.Tangent.x, v.Tangent.y, v.Tangent.z), worldXform);
				tangent.Normalize();
				v.Tangent = Vector4(tangent.x, tangent.y, tangent.z, v.Tangent.w * handednessFlip);
			}

			if (!vertices.empty())
			{
				BoundingBox::CreateFromPoints(sub.Bounds, vertices.size(),
					reinterpret_cast<const DirectX::XMFLOAT3*>(&vertices[0].Position), sizeof(Vertex));
			}

			sub.IndexCount = static_cast<u32>(indices.size());
			allVertices.insert(allVertices.end(), vertices.begin(), vertices.end());
			allSkin.insert(allSkin.end(), skin.begin(), skin.end());
			allIndices.insert(allIndices.end(), indices.begin(), indices.end());

			math::MergeBounds(mesh.Bounds, sub.Bounds);
			mesh.SubMeshes.push_back(std::move(sub));
		}

		mesh.VertexCount = static_cast<u32>(allVertices.size());
		mesh.IndexCount  = static_cast<u32>(allIndices.size());
		mesh.Vertices    = std::move(allVertices);
		mesh.Skin        = std::move(allSkin);
		mesh.Indices     = std::move(allIndices);

		KOI_LOG(Import, Trace, "Mesh '{}': {} submesh(es), {} verts, {} indices",
			mesh.Name, mesh.SubMeshes.size(), mesh.VertexCount, mesh.IndexCount);

		math::MergeBounds(model.Bounds, mesh.Bounds);
		model.Meshes.push_back(std::move(mesh));
	}

	void Loader::LoadMaterials(ModelAsset& model)
	{
		ZoneScoped;
		for (fastgltf::Material& gltfMat : Asset->materials)
		{
			ImportMaterial mat;
			mat.Name = gltfMat.name;
			mat.DoubleSided = gltfMat.doubleSided;

			switch (gltfMat.alphaMode)
			{
				using enum fastgltf::AlphaMode;
			case Mask:  mat.Mode = ImportMaterial::AlphaMode::Mask;  break;
			case Blend: mat.Mode = ImportMaterial::AlphaMode::Blend; break;
			default:    mat.Mode = ImportMaterial::AlphaMode::Opaque; break;
			}

			mat.MaterialConstants.AlphaCutoff = gltfMat.alphaCutoff;

			// PBR
			auto& pbr = gltfMat.pbrData;
			mat.MaterialConstants.BaseColorFactor = Vector4(
				pbr.baseColorFactor[0], pbr.baseColorFactor[1],
				pbr.baseColorFactor[2], pbr.baseColorFactor[3]);

			mat.MaterialConstants.MetallicFactor = pbr.metallicFactor;
			mat.MaterialConstants.RoughnessFactor = pbr.roughnessFactor;

			if (pbr.baseColorTexture)
			{
				mat.BaseColorTextureIdx = LoadTexture(model, static_cast<u32>(pbr.baseColorTexture->textureIndex));
			}

			if (pbr.metallicRoughnessTexture)
			{
				mat.MetallicRoughnessTextureIdx = LoadTexture(model, static_cast<u32>(pbr.metallicRoughnessTexture->textureIndex));
			}

			if (gltfMat.normalTexture)
			{
				mat.NormalTextureIdx = LoadTexture(model, static_cast<u32>(gltfMat.normalTexture->textureIndex));
				mat.MaterialConstants.NormalScale = gltfMat.normalTexture->scale;
			}

			if (gltfMat.occlusionTexture)
			{
				mat.OcclusionTextureIdx = LoadTexture(model, static_cast<u32>(gltfMat.occlusionTexture->textureIndex));
				mat.MaterialConstants.OcclusionStrength = gltfMat.occlusionTexture->strength;
			}

			if (gltfMat.emissiveTexture)
			{
				mat.EmissiveTextureIdx = LoadTexture(model, static_cast<u32>(gltfMat.emissiveTexture->textureIndex));
			}
			mat.MaterialConstants.EmissiveFactor = Vector3(gltfMat.emissiveFactor[0], gltfMat.emissiveFactor[1], gltfMat.emissiveFactor[2]);

			model.Materials.push_back(std::move(mat));
		}
	}

	u32 Loader::LoadTexture(ModelAsset& model, u32 textureIndex)
	{
		ZoneScoped;

		fastgltf::Texture& gltfTexture = Asset->textures[textureIndex];
		if (!gltfTexture.imageIndex.has_value())
		{
			return u32(-1);
		}

		const u32 imageIndex = static_cast<u32>(*gltfTexture.imageIndex);
		if (auto it = LoadedImages.find(imageIndex); it != LoadedImages.end())
			return it->second;

		const u32 idx = static_cast<u32>(model.Images.size());
		fastgltf::Image& gltfImage = Asset->images[imageIndex];

		ImageAsset img{};

		if (!DecodeEmbeddedImages && !std::holds_alternative<fastgltf::sources::URI>(gltfImage.data))
		{
			// Import extracts these to files; until then the material stays untextured
			return u32(-1);
		}

		if (std::holds_alternative<fastgltf::sources::URI>(gltfImage.data))
		{
			// Standalone file: record where it lives and leave Pixels empty. The texture
			// AssetCache decodes it, so the same file referenced by another model resolves to
			// the same GPU texture instead of a second copy
			auto& uri = std::get<fastgltf::sources::URI>(gltfImage.data);

			if (uri.fileByteOffset != 0 || !uri.uri->isLocalPath())
			{
				throw std::runtime_error(std::format("image {} isn't a plain local file", uri.uri->string()));
			}

			// Using virtual path to prevent texture loading process try to query from VFS path
			img.Path = VirtualBase + "/" + uri.uri->fspath().generic_string();
			img.Name = uri.uri->fspath().filename().string();
		}
		else
		{
			// Embedded: there is no file to point at, so decode here and hand the pixels to the
			// cache under a synthetic key derived from the container it came out of
			const stbi_uc* encoded = nullptr;
			size_t encodedSize     = 0;

			if (std::holds_alternative<fastgltf::sources::Array>(gltfImage.data))
			{
				auto& array = std::get<fastgltf::sources::Array>(gltfImage.data);
				encoded     = reinterpret_cast<const stbi_uc*>(array.bytes.data());
				encodedSize = array.bytes.size();
			}
			else if (std::holds_alternative<fastgltf::sources::BufferView>(gltfImage.data))
			{
				auto& source = std::get<fastgltf::sources::BufferView>(gltfImage.data);

				fastgltf::BufferView& view   = Asset->bufferViews[source.bufferViewIndex];
				fastgltf::Buffer&     buffer = Asset->buffers[view.bufferIndex];

				if (std::holds_alternative<fastgltf::sources::Array>(buffer.data))
				{
					// The view is a window into the buffer
					auto& array = std::get<fastgltf::sources::Array>(buffer.data);
					encoded     = reinterpret_cast<const stbi_uc*>(array.bytes.data()) + view.byteOffset;
					encodedSize = view.byteLength;
				}
			}
			else
			{
				throw std::runtime_error(std::format("image {} has an unsupported data source", imageIndex));
			}

			if (!encoded || encodedSize == 0)
			{
				KOI_LOG(Import, Warn, "Texture image index {} has no readable data", imageIndex);
				return u32(-1);
			}

			stbi_uc* pixels = stbi_load_from_memory(
				encoded, static_cast<i32>(encodedSize),
				&img.Width, &img.Height, &img.Channels, 4);

			if (!pixels)
			{
				KOI_LOG(Import, Warn, "Failed to decode embedded texture image index {}", imageIndex);
				return u32(-1);
			}

			KOI_ASSERT(img.Width > 0 && img.Height > 0);

			// stbi was asked for 4 components, so the returned data is always RGBA
			// regardless of the file's native channel count.
			img.Channels = 4;
			const size_t byteCount = static_cast<size_t>(img.Width) * img.Height * 4;
			img.Pixels.assign(pixels, pixels + byteCount);
			stbi_image_free(pixels);

			img.Path = fmt::format("{}#image{}", VirtualPath, imageIndex);
			img.Name = gltfTexture.name.empty() ? fmt::format("Image_{}", imageIndex) : std::string(gltfTexture.name);
		}

		model.Images.push_back(std::move(img));
		LoadedImages.emplace(imageIndex, idx);
		return idx;
	}
}
