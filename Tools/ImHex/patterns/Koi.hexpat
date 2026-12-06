#pragma author Koi
#pragma description Koi binary asset (.kmesh, .ktex, .kmat, .kskel, .kanim)
#pragma magic [ 4B 4F 49 41 ] @ 0x00
#pragma endian little
#pragma array_limit 0x10000000
#pragma pattern_limit 0x10000000

import std.mem;
import std.string;

// Mirrors Koi/Engine/Assets/{AssetFile,MeshFile,TextureFile,MaterialFile,SkeletonFile,AnimationFile}.h; keep them in step
namespace koi
{
	enum AssetFileType : u16
	{
		Unknown,
		Mesh,
		Texture,
		Material,
		Skeleton,
		Animation,
		Prefab,
	};

	enum DXGIFormat : u32
	{
		UNKNOWN = 0,
		R32G32B32A32_TYPELESS = 1,
		R32G32B32A32_FLOAT = 2,
		R32G32B32A32_UINT = 3,
		R32G32B32A32_SINT = 4,
		R32G32B32_TYPELESS = 5,
		R32G32B32_FLOAT = 6,
		R32G32B32_UINT = 7,
		R32G32B32_SINT = 8,
		R16G16B16A16_TYPELESS = 9,
		R16G16B16A16_FLOAT = 10,
		R16G16B16A16_UNORM = 11,
		R16G16B16A16_UINT = 12,
		R16G16B16A16_SNORM = 13,
		R16G16B16A16_SINT = 14,
		R32G32_TYPELESS = 15,
		R32G32_FLOAT = 16,
		R32G32_UINT = 17,
		R32G32_SINT = 18,
		R32G8X24_TYPELESS = 19,
		D32_FLOAT_S8X24_UINT = 20,
		R32_FLOAT_X8X24_TYPELESS = 21,
		X32_TYPELESS_G8X24_UINT = 22,
		R10G10B10A2_TYPELESS = 23,
		R10G10B10A2_UNORM = 24,
		R10G10B10A2_UINT = 25,
		R11G11B10_FLOAT = 26,
		R8G8B8A8_TYPELESS = 27,
		R8G8B8A8_UNORM = 28,
		R8G8B8A8_UNORM_SRGB = 29,
		R8G8B8A8_UINT = 30,
		R8G8B8A8_SNORM = 31,
		R8G8B8A8_SINT = 32,
		R16G16_TYPELESS = 33,
		R16G16_FLOAT = 34,
		R16G16_UNORM = 35,
		R16G16_UINT = 36,
		R16G16_SNORM = 37,
		R16G16_SINT = 38,
		R32_TYPELESS = 39,
		D32_FLOAT = 40,
		R32_FLOAT = 41,
		R32_UINT = 42,
		R32_SINT = 43,
		R24G8_TYPELESS = 44,
		D24_UNORM_S8_UINT = 45,
		R24_UNORM_X8_TYPELESS = 46,
		X24_TYPELESS_G8_UINT = 47,
		R8G8_TYPELESS = 48,
		R8G8_UNORM = 49,
		R8G8_UINT = 50,
		R8G8_SNORM = 51,
		R8G8_SINT = 52,
		R16_TYPELESS = 53,
		R16_FLOAT = 54,
		D16_UNORM = 55,
		R16_UNORM = 56,
		R16_UINT = 57,
		R16_SNORM = 58,
		R16_SINT = 59,
		R8_TYPELESS = 60,
		R8_UNORM = 61,
		R8_UINT = 62,
		R8_SNORM = 63,
		R8_SINT = 64,
		A8_UNORM = 65,
		R1_UNORM = 66,
		R9G9B9E5_SHAREDEXP = 67,
		R8G8_B8G8_UNORM = 68,
		G8R8_G8B8_UNORM = 69,
		BC1_TYPELESS = 70,
		BC1_UNORM = 71,
		BC1_UNORM_SRGB = 72,
		BC2_TYPELESS = 73,
		BC2_UNORM = 74,
		BC2_UNORM_SRGB = 75,
		BC3_TYPELESS = 76,
		BC3_UNORM = 77,
		BC3_UNORM_SRGB = 78,
		BC4_TYPELESS = 79,
		BC4_UNORM = 80,
		BC4_SNORM = 81,
		BC5_TYPELESS = 82,
		BC5_UNORM = 83,
		BC5_SNORM = 84,
		B5G6R5_UNORM = 85,
		B5G5R5A1_UNORM = 86,
		B8G8R8A8_UNORM = 87,
		B8G8R8X8_UNORM = 88,
		R10G10B10_XR_BIAS_A2_UNORM = 89,
		B8G8R8A8_TYPELESS = 90,
		B8G8R8A8_UNORM_SRGB = 91,
		B8G8R8X8_TYPELESS = 92,
		B8G8R8X8_UNORM_SRGB = 93,
		BC6H_TYPELESS = 94,
		BC6H_UF16 = 95,
		BC6H_SF16 = 96,
		BC7_TYPELESS = 97,
		BC7_UNORM = 98,
		BC7_UNORM_SRGB = 99,
	};

	bitfield AssetFileFlags
	{
		Cooked : 1;
		padding : 31;
	};

	bitfield ChunkFlags
	{
		EditorOnly : 1;
		padding : 15;
	};

	bitfield TextureFileFlags
	{
		SRGB : 1;
		NormalMap : 1;
		HasAlpha : 1;
		padding : 29;
	};

	bitfield MeshFlags
	{
		Skinned : 1;
		padding : 31;
	};

	enum VertexLayout : u32 { Interleaved = 1 };
	enum AnimationPath : u8 { Translation, Rotation, Scale };
	enum AnimationInterpolation : u8 { Step, Linear, CubicSpline };
	enum TextureKind : u8 { Color, Linear, NormalMap, Grayscale, HDR };
	enum MaterialValueType : u8 { Float, Float2, Float3, Float4, Texture };
	enum MaterialAlphaMode : u8 { Opaque, Mask, Blend };

	fn file_type() { return std::mem::read_unsigned(0x06, 2); };

	// Offset of the first chunk with this FourCC, 0 when there is none
	fn find_chunk(u32 code)
	{
		u32 count = std::mem::read_unsigned(0x24, 4);
		u64 table = std::mem::read_unsigned(0x28, 8);
		for (u32 i = 0, i < count, i += 1)
		{
			u64 entry = table + i * 24;
			if (std::mem::read_unsigned(entry, 4) == code)
				return std::mem::read_unsigned(entry + 8, 8);
		}
		return 0;
	};

	fn strings() { return koi::find_chunk(0x53525453); };  // STRS
	fn read_name(u32 offset, u32 length) { return std::mem::read_string(koi::strings() + offset, length); };

	struct UUID { u8 Bytes[16]; } [[static, format("koi::format_uuid")]];

	fn format_uuid(UUID id)
	{
		str s = "";
		bool nil = true;
		for (u8 i = 0, i < 16, i += 1)
		{
			if (i == 4 || i == 6 || i == 8 || i == 10) s += "-";
			s += std::format("{:02x}", id.Bytes[i]);
			if (id.Bytes[i] != 0) nil = false;
		}
		return nil ? "(none)" : s;
	};

	struct Vector2 { float x, y; }       [[static, format("koi::format_vec2")]];
	struct Vector3 { float x, y, z; }    [[static, format("koi::format_vec3")]];
	struct Vector4 { float x, y, z, w; } [[static, format("koi::format_vec4")]];

	fn format_vec2(Vector2 v) { return std::format("({:.4f}, {:.4f})", v.x, v.y); };
	fn format_vec3(Vector3 v) { return std::format("({:.4f}, {:.4f}, {:.4f})", v.x, v.y, v.z); };
	fn format_vec4(Vector4 v) { return std::format("({:.4f}, {:.4f}, {:.4f}, {:.4f})", v.x, v.y, v.z, v.w); };

	// Mesh

	struct MeshHeader
	{
		VertexLayout Layout;
		u32          VertexCount;
		u32          IndexCount;
		u32          SubmeshCount;
		u32          MaterialSlotCount;
		MeshFlags    Flags;
		Vector3      BoundsMin;
		Vector3      BoundsMax;
	};

	struct Vertex
	{
		Vector3 Position;
		Vector3 Normal;
		Vector4 Tangent;
		Vector2 UV;
	} [[static]];

	struct MeshSubmesh
	{
		u32     IndexOffset;
		u32     IndexCount;
		s32     VertexOffset;
		u32     MaterialSlot;
		Vector3 BoundsMin;
		Vector3 BoundsMax;
	} [[format("koi::format_submesh")]];

	fn format_submesh(MeshSubmesh s) { return std::format("{} indices from {}, slot {}", s.IndexCount, s.IndexOffset, s.MaterialSlot); };

	struct MeshMaterialSlot
	{
		UUID Material;
		u32  NameOffset;
		u32  NameLength;
		if (NameLength > 0) char Name[NameLength] @ koi::strings() + NameOffset;
	} [[format("koi::format_slot")]];

	fn format_slot(MeshMaterialSlot s) { return std::format("{} -> {}", koi::read_name(s.NameOffset, s.NameLength), koi::format_uuid(s.Material)); };

	struct SkinVertex
	{
		Vector4 Weights;
		u16     Joints[4];
	} [[static, format("koi::format_skin")]];

	fn format_skin(SkinVertex v)
	{
		return std::format("{} {} {} {} @ {:.3f} {:.3f} {:.3f} {:.3f}", v.Joints[0], v.Joints[1], v.Joints[2], v.Joints[3],
			v.Weights.x, v.Weights.y, v.Weights.z, v.Weights.w);
	};

	struct MeshBone
	{
		Vector4 InverseBind[4];  // rows
		u32     Joint;
	} [[static, format("koi::format_bone")]];

	fn format_bone(MeshBone b) { return std::format("joint {}", b.Joint); };

	struct ModelImportSettings
	{
		float Scale;
		bool  ImportMaterials;
		padding[3];
		u32   Reserved[2];
	};

	// Skeleton

	struct SkeletonHeader
	{
		u32 JointCount;
		u32 Flags;
	};

	struct SkeletonJoint
	{
		s32     Parent;
		u32     NameOffset;
		u32     NameLength;
		Vector3 Translation;
		Vector4 Rotation;
		Vector3 Scale;
		if (NameLength > 0) char Name[NameLength] @ koi::strings() + NameOffset;
	} [[format("koi::format_joint")]];

	fn format_joint(SkeletonJoint j) { return std::format("{} (parent {})", koi::read_name(j.NameOffset, j.NameLength), j.Parent); };

	// Animation

	struct AnimationHeader
	{
		UUID  Skeleton;
		float Duration;
		u32   ChannelCount;
		u32   TimeCount;
		u32   ValueCount;
	};

	struct AnimationChannel
	{
		u32                    Joint;
		AnimationPath          Path;
		AnimationInterpolation Interpolation;
		u16                    Reserved;
		u32                    KeyCount;
		u32                    TimeOffset;
		u32                    ValueOffset;
	} [[format("koi::format_channel")]];

	fn format_channel(AnimationChannel c) { return std::format("joint {} {}, {} {} key(s)", c.Joint, c.Path, c.KeyCount, c.Interpolation); };

	// Texture

	struct TextureHeader
	{
		DXGIFormat       Format;
		u32              Width;
		u32              Height;
		u32              MipLevels;
		u32              ArraySize;
		TextureFileFlags Flags;
		u32              Reserved[2];
	};

	struct TextureSubresourceLayout
	{
		u64 Offset;
		u32 RowPitch;
		u32 NumRows;
		u32 RowBytes;
		u32 Reserved;
		if (NumRows > 0) u8 Pixels[RowPitch * (NumRows - 1) + RowBytes] @ koi::find_chunk(0x54445854) + Offset;  // TXDT
	} [[format("koi::format_subresource")]];

	fn format_subresource(TextureSubresourceLayout s) { return std::format("{} rows of {} bytes (pitch {})", s.NumRows, s.RowBytes, s.RowPitch); };

	struct TextureImportSettings
	{
		TextureKind Kind;
		bool        GenerateMips;
		bool        Compress;
		u8          Reserved0;
		u32         Reserved[3];
	};

	// Material

	struct MaterialFileHeader
	{
		u32       NameOffset;
		u32       NameLength;
		u32       TemplateOffset;
		u32       TemplateLength;
		MaterialAlphaMode AlphaMode;
		bool      DoubleSided;
		u8        ShadingModel;
		u8        Reserved0;
		u32       ParamCount;
		u32       Reserved[2];
		if (NameLength > 0) char Name[NameLength] @ koi::strings() + NameOffset;
		if (TemplateLength > 0) char Template[TemplateLength] @ koi::strings() + TemplateOffset;
	} [[format("koi::format_material")]];

	fn format_material(MaterialFileHeader h) { return koi::read_name(h.NameOffset, h.NameLength); };

	struct MaterialFileParam
	{
		u32               NameOffset;
		u32               NameLength;
		MaterialValueType Type;
		padding[3];
		float             Value[4];
		UUID              Texture;
		u32               Reserved;
		if (NameLength > 0) char Name[NameLength] @ koi::strings() + NameOffset;
	} [[format("koi::format_param")]];

	fn format_param(MaterialFileParam p)
	{
		str name = koi::read_name(p.NameOffset, p.NameLength);
		match (p.Type)
		{
			(MaterialValueType::Float):  return std::format("{} = {:.4f}", name, p.Value[0]);
			(MaterialValueType::Float2): return std::format("{} = ({:.4f}, {:.4f})", name, p.Value[0], p.Value[1]);
			(MaterialValueType::Float3): return std::format("{} = ({:.4f}, {:.4f}, {:.4f})", name, p.Value[0], p.Value[1], p.Value[2]);
			(MaterialValueType::Float4): return std::format("{} = ({:.4f}, {:.4f}, {:.4f}, {:.4f})", name, p.Value[0], p.Value[1], p.Value[2], p.Value[3]);
			(MaterialValueType::Texture): return std::format("{} = {}", name, koi::format_uuid(p.Texture));
			(_): return name;
		}
	};

	// Container

	struct ChunkEntry
	{
		char       Type[4];
		u16        Version;
		ChunkFlags Flags;
		u64        Offset;
		u64        Size;

		match (koi::file_type(), std::mem::read_unsigned(addressof(Type), 4))
		{
			(AssetFileType::Mesh, 0x4448534D):     MeshHeader Data @ Offset;                    // MSHD
			(AssetFileType::Mesh, 0x54524556):     Vertex Data[Size / 48] @ Offset;             // VERT
			(AssetFileType::Mesh, 0x58444E49):     u32 Data[Size / 4] @ Offset;                 // INDX
			(AssetFileType::Mesh, 0x4D425553):     MeshSubmesh Data[Size / 40] @ Offset;        // SUBM
			(AssetFileType::Mesh, 0x544C534D):     MeshMaterialSlot Data[Size / 24] @ Offset;   // MSLT
			(AssetFileType::Mesh, 0x53504D49):     ModelImportSettings Data @ Offset;           // IMPS
			(AssetFileType::Mesh, 0x4E494B53):     SkinVertex Data[Size / 24] @ Offset;         // SKIN
			(AssetFileType::Mesh, 0x454E4F42):     MeshBone Data[Size / 68] @ Offset;           // BONE
			(AssetFileType::Mesh, 0x4C454B53):     UUID Data @ Offset;                          // SKEL
			(AssetFileType::Skeleton, 0x44484B53): SkeletonHeader Data @ Offset;                // SKHD
			(AssetFileType::Skeleton, 0x53544E4A): SkeletonJoint Data[Size / 52] @ Offset;      // JNTS
			(AssetFileType::Animation, 0x44484E41): AnimationHeader Data @ Offset;              // ANHD
			(AssetFileType::Animation, 0x4E484341): AnimationChannel Data[Size / 20] @ Offset;  // ACHN
			(AssetFileType::Animation, 0x4D495441): float Data[Size / 4] @ Offset;              // ATIM
			(AssetFileType::Animation, 0x4C415641): float Data[Size / 4] @ Offset;              // AVAL
			(AssetFileType::Texture, 0x44485854):  TextureHeader Data @ Offset;                 // TXHD
			(AssetFileType::Texture, 0x52535854):  TextureSubresourceLayout Data[Size / 24] @ Offset;  // TXSR
			(AssetFileType::Texture, 0x53504D49):  TextureImportSettings Data @ Offset;         // IMPS
			(AssetFileType::Material, 0x4448544D): MaterialFileHeader Data @ Offset;            // MTHD
			(AssetFileType::Material, 0x4D52504D): MaterialFileParam Data[Size / 48] @ Offset;  // MPRM
			(_, 0x53525453):                       char Data[Size] @ Offset;                    // STRS
			(_, 0x50435253):                       char Data[Size] @ Offset;                    // SRCP
			(_, _):                                u8 Data[Size] @ Offset;
		}
	} [[format("koi::format_chunk")]];

	fn format_chunk(ChunkEntry c)
	{
		return std::format("{} v{}, {} bytes{}", c.Type, c.Version, c.Size,
			c.Flags.EditorOnly ? ", editor only" : "");
	};

	struct AssetFileHeader
	{
		char           Magic[4];
		u16            FormatVersion;
		AssetFileType  Type;
		UUID           Id;
		u64            SourceHash [[format("koi::format_hash")]];
		u32            ImporterVersion;
		u32            ChunkCount;
		u64            ChunkTableOffset;
		AssetFileFlags Flags;
		u32            Reserved[3];
	};

	fn format_hash(u64 v) { return std::format("0x{:016X}", v); };
}

koi::AssetFileHeader header @ 0x00;
koi::ChunkEntry chunks[header.ChunkCount] @ header.ChunkTableOffset;
