#include "Koi/Engine/Assets/MeshFile.h"
#include "Koi/Engine/Diagnostics/Profiling.h"

namespace koi
{
	std::string_view PreparedMesh::SlotName(const MeshMaterialSlot& slot) const
	{
		if (static_cast<u64>(slot.NameOffset) + slot.NameLength > Strings.size()) return {};
		return Strings.substr(slot.NameOffset, slot.NameLength);
	}

	Result<std::shared_ptr<const PreparedMesh>> PreparedMesh::Read(AssetFile file)
	{
		ZoneScoped;

		if (file.Type() != AssetFileType::Mesh)
		{
			return Error::Make("it isn't a mesh, it holds a {}", AssetFile::ToString(file.Type()));
		}

		auto prepared = std::make_shared<PreparedMesh>(PreparedMesh{ .File = std::move(file) });
		const AssetFile& f = prepared->File;

		prepared->Header    = f.ChunkAs<MeshHeader>(MeshChunk::Header);
		prepared->Vertices  = f.ChunkArray<Vertex>(MeshChunk::Vertices);
		prepared->Indices   = f.ChunkArray<u32>(MeshChunk::Indices);
		prepared->Submeshes = f.ChunkArray<MeshSubmesh>(MeshChunk::Submeshes);
		prepared->Slots     = f.ChunkArray<MeshMaterialSlot>(MeshChunk::MaterialSlots);

		const std::span<const byte> strings = f.ChunkBytes(MeshChunk::Strings);
		prepared->Strings = std::string_view(reinterpret_cast<const char*>(strings.data()), strings.size());

		const MeshHeader* header = prepared->Header;
		if (!header || header->Layout != VertexLayout::Interleaved)
		{
			return Error::Make("it has no mesh header, or a vertex layout this build can't read. Reimport it");
		}

		if (prepared->Vertices.size() != header->VertexCount
			|| prepared->Indices.size() != header->IndexCount
			|| prepared->Submeshes.size() != header->SubmeshCount
			|| prepared->Slots.size() != header->MaterialSlotCount
			|| prepared->Vertices.empty()
			|| prepared->Indices.empty()
			|| prepared->Submeshes.empty())
		{
			return Error::Make("it says it has {} vertices, {} indices and {} submesh(es), but the data doesn't match. Reimport it",
				header->VertexCount, header->IndexCount, header->SubmeshCount);
		}

		if (header->Flags & static_cast<u32>(MeshFlags::Skinned))
		{
			prepared->Skin  = f.ChunkArray<SkinVertex>(MeshChunk::Skin);
			prepared->Bones = f.ChunkArray<MeshBone>(MeshChunk::Bones);
			if (prepared->Skin.size() != header->VertexCount || prepared->Bones.empty())
			{
				return Error::Make("it says it's skinned, but its skin data doesn't match its vertices. Reimport it");
			}

			const u32 boneCount = static_cast<u32>(prepared->Bones.size());
			for (const SkinVertex& skin : prepared->Skin)
			{
				if ((skin.Joints01 & 0xFFFF) >= boneCount
					|| (skin.Joints01 >> 16) >= boneCount
					|| (skin.Joints23 & 0xFFFF) >= boneCount
					|| (skin.Joints23 >> 16) >= boneCount)
				{
					return Error::Make("a vertex is skinned to a bone it doesn't have. Reimport it");
				}
			}
		}

		for (const MeshSubmesh& sub : prepared->Submeshes)
		{
			if (static_cast<u64>(sub.IndexOffset) + sub.IndexCount > header->IndexCount
				|| sub.VertexOffset < 0
				|| static_cast<u32>(sub.VertexOffset) >= header->VertexCount
				|| sub.MaterialSlot > header->MaterialSlotCount)
			{
				return Error::Make("it has a submesh pointing outside its own data. Reimport it");
			}
		}

		return prepared;
	}
}
