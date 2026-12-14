#pragma once
#include <toml++/toml.hpp>
#include <filesystem>
#include <optional>
#include <string>

namespace koi::editor
{
	namespace fs = std::filesystem;

	// Per-project editor state in <project>/.koi/Editor.toml
	struct EditorState
	{
		std::optional<std::string> Scene;  // the scene open at shutdown
		toml::table                Panels; // one [panels.<Name>] table per panel

		[[nodiscard]] static EditorState Read(const fs::path& path);
		void Write(const fs::path& path) const;
	};
}
