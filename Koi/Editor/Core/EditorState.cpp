#include "Koi/Editor/Core/EditorState.h"
#include "Koi/Engine/Core/Serializer.h"
#include "Koi/Engine/Logging/Logger.h"
#include <fstream>

namespace koi::editor
{
	EditorState EditorState::Read(const fs::path& path)
	{
		EditorState state;
		if (!fs::exists(path)) return state;

		try
		{
			const toml::table root = toml::parse_file(path.string());
			state.Scene = root["scene"].value<std::string>();
			if (const toml::table* panels = root["panels"].as_table())
			{
				state.Panels = *panels;
			}
		}
		catch (const toml::parse_error& e)
		{
			KOI_LOG(Editor, Warn, "Editor state '{}' did not parse: {}", path.string(), e.description());
		}
		return state;
	}

	void EditorState::Write(const fs::path& path) const
	{
		toml::table root;
		root.insert("panels", Panels);
		if (Scene)
		{
			root.insert("scene", *Scene);
		}

		std::error_code ec;
		fs::create_directories(path.parent_path(), ec);

		std::ofstream out(path, std::ios::trunc);
		if (out)
		{
			out << koi::utils::TomlDocument(root);
			KOI_LOG(Editor, Debug, "Saved editor state to '{}'", path.string());
		}
		else
		{
			KOI_LOG(Editor, Error, "Could not write editor state to '{}'", path.string());
		}
	}
}
