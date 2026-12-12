/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Configuration-driven syntax system.
//
//   LanguageDefinition : what a language is (lexer provider, keywords, detection rules, comments, editor behavior)
//   LexerInfo          : what a Lexilla lexer can do (properties, keyword sets, styles), read from the lexer itself
//   Theme              : how token categories / lexer styles look
//   UserOverrides      : user changes, stored separately from the shipped configuration
//
// Built-in configuration : <exe>\Packages\syntax\{languages,themes,samples}
// User configuration     : <AppData>\syntax\user\{languages,themes,file-associations.json,syntax-overrides.json}
//
// Lexer providers: "lexilla" (native lexers of the bundled Lexilla 5.0.1) and "none" (plain text).
// A TextMate grammar provider is not implemented yet: such definitions fall back to plain text with a diagnostic.

#include "json\picojson.h"

class CEditorCtrl;

namespace Syntax
{
	// unified token categories, most general first (a style of "comment.doc" inherits from "comment")
	const std::vector<std::string>& TokenCategories();
	std::string InferTokenCategory(const std::string& styleName, const std::string& tags);

	struct StyleSpec
	{
		int fore = -1;        // COLORREF or -1 (inherit)
		int back = -1;
		int bold = -1;        // 1 / 0 / -1 (inherit)
		int italic = -1;
		int underline = -1;
		std::string font;     // empty = inherit
		int size = 0;         // points, 0 = inherit

		void Merge(const StyleSpec& over); // property level: only the properties set in "over" replace
		bool IsEmpty() const { return fore < 0 && back < 0 && bold < 0 && italic < 0 && underline < 0 && font.empty() && size <= 0; }
		picojson::value ToJson() const;
		static StyleSpec FromJson(const picojson::value& v);
	};
	using StyleMap = std::map<int, StyleSpec>;

	std::string ColorToHex(int color);
	int HexToColor(const std::string& hex); // -1 when invalid

	struct LexerPropertyInfo
	{
		std::string name;
		int type = 0; // 0 boolean, 1 integer, 2 string (Lexilla SC_TYPE_*)
		std::string description;
	};

	struct LexerStyleInfo
	{
		int id = 0;
		std::string name;
		std::string tags;
		std::string description;
		std::string category;
	};

	struct LexerInfo
	{
		std::string name;
		bool available = false;
		bool hasNamedStyles = false; // style metadata comes from the lexer, otherwise from lexer-styles.json
		std::vector<LexerPropertyInfo> properties;
		std::vector<std::string> keywordSets;
		std::vector<LexerStyleInfo> styles;
	};

	struct LanguageDefinition
	{
		std::string id;
		std::string displayName;
		std::vector<std::string> aliases;
		std::string category;
		std::string description;
		std::string provider = "none";  // lexilla | none | textmate (not implemented)
		std::string lexer;              // effective lexer name ("" = plain text)
		std::string configuredLexer;    // lexer named by the configuration
		std::string supportLevel;       // native | shared | approximate | plain | native-generic
		std::string supportNote;
		std::string legacyKey;          // key used by older VinaText features (compiler, debugger, autocomplete packages)
		std::string source;             // built-in | user | user-override | lexilla-auto
		CString definitionFile;         // file the definition was loaded from (user file for user definitions)
		std::vector<std::string> extensions, filenames, filenamePatterns, firstLine;
		int priority = 50;
		std::map<int, std::string> keywords;       // configured keyword sets
		std::map<int, std::string> keywordsAdd;    // user additions
		std::map<int, std::string> keywordsRemove; // user removals
		std::map<std::string, std::string> properties;
		std::string lineComment, blockCommentStart, blockCommentEnd;
		std::vector<std::pair<std::string, std::string>> brackets, autoClosingPairs, surroundingPairs;
		std::string wordChars;
		int tabSize = 0;          // 0 = application default
		int insertSpaces = -1;    // -1 = keep file/application setting
		bool highlightingEnabled = true;
		bool foldingEnabled = true;
		std::string foldingMethod = "lexer";
		std::string previewFile;
		picojson::object builtinJson; // shipped definition
		picojson::object userJson;    // user override (shallow, per top level key)

		std::string EffectiveKeywords(int set) const;
		bool IsPlainText() const { return lexer.empty() || !highlightingEnabled; }
	};

	struct Theme
	{
		std::string id, name, type, extends, source, path, description;
		bool languageStylesComplete = false; // a language map lists every style of that language (legacy themes)
		bool useApplicationEditorColors = false; // "editorColors": "application": keep the VinaText theme background/foreground
		StyleSpec editor;                     // editor default foreground / background
		std::map<std::string, StyleSpec> tokens;
		std::map<std::string, StyleMap> languages;
		std::map<std::string, StyleMap> lexers;
		picojson::value ToJson() const;
		static bool FromJson(const picojson::value& v, Theme& out, std::string& error);
	};

	struct UserOverrides
	{
		std::map<std::string, StyleSpec> tokens;
		std::map<std::string, StyleMap> languages;
		std::map<std::string, StyleMap> lexers;
		picojson::value ToJson() const;
		static UserOverrides FromJson(const picojson::value& v);
	};

	struct Diagnostic
	{
		std::string file;
		std::string message;
	};

	// configuration used to style one editor: committed configuration or the working copies of the dialog
	struct ApplyContext
	{
		const Theme* theme = nullptr;           // resolved (inheritance flattened)
		const UserOverrides* overrides = nullptr;
	};

	class Engine
	{
	public:
		static Engine& Instance();

		bool Initialize(HMODULE hLexilla, const CString& strBuiltinDir, const CString& strUserDir);
		bool IsReady() const { return m_bReady; }
		void ReloadConfiguration();

		// lexers
		const std::vector<std::string>& LexerNames() const { return m_LexerNames; }
		bool IsLexerAvailable(const std::string& name) const;
		const LexerInfo& GetLexerInfo(const std::string& name);
		void* CreateLexer(const std::string& name) const;
		void* CreateLexerFunction() const { return m_pCreateLexer; }   // Lexilla CreateLexer (for lexing outside an editor)

		// languages
		std::vector<const LanguageDefinition*> Languages() const; // sorted by display name
		const LanguageDefinition* FindLanguage(const std::string& idOrAlias) const;
		const LanguageDefinition* FindLanguage(const CString& idOrAlias) const;
		std::string Detect(const CString& strPath, const std::string& firstLine, std::string* pReason = nullptr) const;
		std::string DetectWith(const CString& strPath, const std::string& firstLine, const std::map<std::string, std::string>& userAssociations,
			const std::map<std::string, LanguageDefinition>* pWorkingLanguages, std::string* pReason) const;
		bool SaveUserLanguage(const std::string& id, const picojson::object& userJson, std::string& error);
		bool RemoveUserLanguage(const std::string& id);
		static bool BuildLanguage(const picojson::object& builtin, const picojson::object& user, const std::string& source, LanguageDefinition& out, std::string& error);
		void FinalizeLanguage(LanguageDefinition& d) const; // effective lexer and honest support level
		static picojson::object SynthesizeBuiltinJson(const LanguageDefinition& d); // for definitions without a shipped file

		// file associations (internal editor associations: pattern -> language id)
		const std::map<std::string, std::string>& UserAssociations() const { return m_UserAssociations; }
		bool SaveUserAssociations(const std::map<std::string, std::string>& associations);

		// themes
		std::vector<const Theme*> Themes() const;
		const Theme* FindTheme(const std::string& id) const;
		std::string ActiveThemeId() const;
		void SetActiveThemeId(const std::string& id); // "" = automatic (follows the application theme)
		Theme ResolveTheme(const std::string& id) const; // inheritance flattened
		static Theme ResolveThemeIn(const std::map<std::string, Theme>& themes, const std::string& id);
		std::string AutomaticThemeId() const;
		bool SaveUserTheme(const Theme& theme, std::string& error);
		bool DeleteUserTheme(const std::string& id);
		bool ImportVSCodeTheme(const CString& strPath, Theme& out, std::string& report) const;
		bool ExportTheme(const Theme& theme, const CString& strPath) const;

		// user style overrides
		const UserOverrides& Overrides() const { return m_Overrides; }
		bool SaveOverrides(const UserOverrides& overrides);

		// styling
		std::string CategoryOfStyle(const LexerInfo& info, int style) const;
		StyleSpec ResolveStyle(const LanguageDefinition& def, int style, const std::string& category, const ApplyContext& ctx, std::string* pSource = nullptr) const;
		StyleSpec ResolveEditorStyle(const ApplyContext& ctx) const;
		void ApplyLanguage(CEditorCtrl& editor, const LanguageDefinition& def, const ApplyContext& ctx);
		void ApplyLanguageProperties(CEditorCtrl& editor, const LanguageDefinition& def);
		ApplyContext CommittedContext();

		const std::vector<Diagnostic>& Diagnostics() const { return m_Diagnostics; }
		const std::string& StartupInfo() const { return m_strStartupInfo; }
		CString BuiltinDir() const { return m_strBuiltinDir; }
		CString UserDir() const { return m_strUserDir; }
		std::string ReadSample(const LanguageDefinition& def) const;

	private:
		Engine() = default;
		void DiscoverLexers();
		void LoadLexerStyleNames();
		void LoadLanguages();
		void LoadThemes();
		void LoadUserFiles();
		void AddDiagnostic(const CString& file, const std::string& message);

		bool m_bReady = false;
		HMODULE m_hLexilla = NULL;
		void* m_pCreateLexer = nullptr;
		CString m_strBuiltinDir;
		CString m_strUserDir;
		std::vector<std::string> m_LexerNames;
		std::map<std::string, LexerInfo> m_LexerInfoCache;
		std::map<std::string, std::map<int, std::string>> m_LexerStyleNames; // lexer-styles.json
		std::map<std::string, LanguageDefinition> m_Languages;
		std::map<std::string, std::string> m_Aliases; // lower case alias -> id
		std::map<std::string, Theme> m_Themes;
		std::map<std::string, Theme> m_ResolvedThemeCache;
		std::map<std::string, std::string> m_UserAssociations;
		UserOverrides m_Overrides;
		std::string m_strActiveTheme;
		std::vector<Diagnostic> m_Diagnostics;
		std::string m_strStartupInfo;
	};

	// helpers shared with the configuration dialog
	std::string ToUtf8(const CString& str);
	CString FromUtf8(const std::string& str);
	bool ReadTextFile(const CString& strPath, size_t nMaxBytes, std::string& out);
	bool WriteTextFileAtomic(const CString& strPath, const std::string& content);
	bool ParseJson(const std::string& text, picojson::value& out, std::string& error, bool bAllowComments);
	std::string JsonPretty(const picojson::value& v);
}

#define SyntaxEngineMgr Syntax::Engine::Instance()
