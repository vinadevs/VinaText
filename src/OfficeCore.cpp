/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// no precompiled header: tests/office builds this file alone

#include "OfficeCore.h"
#include "Localization.h"
#include "OfficeMinizConfig.h"
#include "miniz/miniz.h"

#include <shlwapi.h>
#include <xmllite.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwctype>

#pragma comment(lib, "xmllite.lib")
#pragma comment(lib, "shlwapi.lib")

using Microsoft::WRL::ComPtr;

namespace Office
{
	namespace
	{
		const wchar_t NS_MC[] = L"http://schemas.openxmlformats.org/markup-compatibility/2006";
		const wchar_t NS_REL[] = L"http://schemas.openxmlformats.org/officeDocument/2006/relationships";
		const wchar_t NS_REL_STRICT[] = L"http://purl.oclc.org/ooxml/officeDocument/relationships";
		const wchar_t NS_XMLNS[] = L"http://www.w3.org/2000/xmlns/";

		bool EndsWithI(const std::wstring& s, const wchar_t* suffix)
		{
			const size_t n = wcslen(suffix);
			return s.size() >= n && _wcsicmp(s.c_str() + s.size() - n, suffix) == 0;
		}

		std::wstring Extension(const std::wstring& path)
		{
			const size_t slash = path.find_last_of(L"\\/");
			const size_t dot = path.find_last_of(L'.');
			if (dot == std::wstring::npos || (slash != std::wstring::npos && dot < slash)) return L"";
			return Lower(path.substr(dot + 1));
		}

		std::string LowerA(std::string s)
		{
			for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
			return s;
		}

		int HexDigit(char c)
		{
			if (c >= '0' && c <= '9') return c - '0';
			if (c >= 'a' && c <= 'f') return c - 'a' + 10;
			if (c >= 'A' && c <= 'F') return c - 'A' + 10;
			return -1;
		}

		std::wstring SizeText(uint64_t bytes)
		{
			wchar_t buffer[64];
			if (bytes >= 1024ull * 1024 * 1024) swprintf_s(buffer, L"%s GB", Loc::Decimal(bytes / (1024.0 * 1024 * 1024), 1).c_str());
			else if (bytes >= 1024ull * 1024) swprintf_s(buffer, L"%s MB", Loc::Decimal(bytes / (1024.0 * 1024), 1).c_str());
			else swprintf_s(buffer, L"%llu KB", (bytes + 1023) / 1024);
			return buffer;
		}

		std::wstring LongPath(const std::wstring& path)
		{
			if (path.size() < MAX_PATH || path.compare(0, 4, L"\\\\?\\") == 0) return path;
			if (path.compare(0, 2, L"\\\\") == 0) return L"\\\\?\\UNC\\" + path.substr(2);
			return L"\\\\?\\" + path;
		}

		// HSL helpers (0..1)
		void RgbToHsl(const Rgba& c, double& h, double& s, double& l)
		{
			const double r = c.r / 255.0, g = c.g / 255.0, b = c.b / 255.0;
			const double mx = (std::max)(r, (std::max)(g, b)), mn = (std::min)(r, (std::min)(g, b));
			l = (mx + mn) / 2;
			if (mx == mn) { h = s = 0; return; }
			const double d = mx - mn;
			s = l > 0.5 ? d / (2 - mx - mn) : d / (mx + mn);
			if (mx == r) h = (g - b) / d + (g < b ? 6 : 0);
			else if (mx == g) h = (b - r) / d + 2;
			else h = (r - g) / d + 4;
			h /= 6;
		}

		double HueToRgb(double p, double q, double t)
		{
			if (t < 0) t += 1;
			if (t > 1) t -= 1;
			if (t < 1.0 / 6) return p + (q - p) * 6 * t;
			if (t < 0.5) return q;
			if (t < 2.0 / 3) return p + (q - p) * (2.0 / 3 - t) * 6;
			return p;
		}

		Rgba HslToRgb(double h, double s, double l, uint8_t a)
		{
			Rgba c;
			c.a = a;
			l = (std::max)(0.0, (std::min)(1.0, l));
			s = (std::max)(0.0, (std::min)(1.0, s));
			if (s == 0) { c.r = c.g = c.b = static_cast<uint8_t>(l * 255 + 0.5); return c; }
			const double q = l < 0.5 ? l * (1 + s) : l + s - l * s;
			const double p = 2 * l - q;
			c.r = static_cast<uint8_t>(HueToRgb(p, q, h + 1.0 / 3) * 255 + 0.5);
			c.g = static_cast<uint8_t>(HueToRgb(p, q, h) * 255 + 0.5);
			c.b = static_cast<uint8_t>(HueToRgb(p, q, h - 1.0 / 3) * 255 + 0.5);
			return c;
		}

		uint32_t BE32(const unsigned char* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }
		uint16_t BE16(const unsigned char* p) { return static_cast<uint16_t>((p[0] << 8) | p[1]); }
		uint16_t LE16(const unsigned char* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
		uint32_t LE32(const unsigned char* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }
	}

	// =================================================================================================== files

	Container DetectContainer(const void* head, size_t size)
	{
		const unsigned char* p = static_cast<const unsigned char*>(head);
		if (size == 0) return Container::Empty;
		if (size >= 4 && p[0] == 'P' && p[1] == 'K' && ((p[2] == 3 && p[3] == 4) || (p[2] == 5 && p[3] == 6))) return Container::Zip;
		static const unsigned char cfb[8] = { 0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1 };
		if (size >= 8 && memcmp(p, cfb, 8) == 0) return Container::Cfb;
		return Container::Other;
	}

	Kind KindFromPath(const std::wstring& path)
	{
		const std::wstring ext = Extension(path);
		if (ext == L"docx" || ext == L"dotx") return Kind::Word;
		if (ext == L"xlsx" || ext == L"xltx") return Kind::Excel;
		if (ext == L"pptx" || ext == L"potx" || ext == L"ppsx") return Kind::PowerPoint;
		return Kind::Unknown;
	}

	Kind LegacyKindFromPath(const std::wstring& path)
	{
		const std::wstring ext = Extension(path);
		if (ext == L"doc" || ext == L"dot") return Kind::Word;
		if (ext == L"xls" || ext == L"xlt") return Kind::Excel;
		if (ext == L"ppt" || ext == L"pot" || ext == L"pps") return Kind::PowerPoint;
		return Kind::Unknown;
	}

	bool IsSupportedPath(const std::wstring& path) { return KindFromPath(path) != Kind::Unknown; }

	const wchar_t* KindName(Kind kind)
	{
		switch (kind)
		{
		case Kind::Word: return Loc::T("office.word_document", L"Word document");
		case Kind::Excel: return Loc::T("office.excel_workbook", L"Excel workbook");
		case Kind::PowerPoint: return Loc::T("office.powerpoint_presentation", L"PowerPoint presentation");
		default: return Loc::T("office.office_document", L"Office document");
		}
	}

	bool CfbHasStream(const std::string& bytes, const wchar_t* name)
	{
		// directory entries are 128 bytes: UTF-16 name (64 bytes), then its length in bytes with the terminator
		if (bytes.size() < 512 || DetectContainer(bytes.data(), bytes.size()) != Container::Cfb) return false;
		const unsigned char* p = reinterpret_cast<const unsigned char*>(bytes.data());
		const unsigned shift = LE16(p + 0x1E);
		if (shift != 9 && shift != 12) return false;
		const size_t sector = size_t(1) << shift;
		const size_t n = wcslen(name);
		if (n == 0 || n > 31) return false;
		const uint16_t nameBytes = static_cast<uint16_t>((n + 1) * 2);
		const size_t limit = (std::min)(bytes.size(), static_cast<size_t>(64u * 1024 * 1024));
		for (size_t off = sector; off + 128 <= limit; off += 128)
		{
			if (LE16(p + off + 64) != nameBytes) continue;
			bool same = true;
			for (size_t i = 0; i < n && same; ++i) same = LE16(p + off + i * 2) == static_cast<uint16_t>(name[i]);
			if (same && LE16(p + off + n * 2) == 0) return true;
		}
		return false;
	}

	bool ReadWholeFile(const std::wstring& path, uint64_t maxBytes, std::string& out, Status& st, FILETIME* pWriteTime)
	{
		out.clear();
		HANDLE h = ::CreateFileW(LongPath(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
		if (h == INVALID_HANDLE_VALUE)
		{
			const DWORD e = ::GetLastError();
			if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND || e == ERROR_INVALID_NAME) st.Set(Error::NotFound, Loc::T("office.the_file_does_not_exist", L"The file does not exist."));
			else if (e == ERROR_ACCESS_DENIED || e == ERROR_SHARING_VIOLATION || e == ERROR_LOCK_VIOLATION) st.Set(Error::AccessDenied, Loc::T("office.access_to_the_file_was_denied_another_program", L"Access to the file was denied. Another program may be using it, or you do not have permission to read it."));
			else st.Set(Error::ReadFailed, Loc::W("office.the_file_could_not_be_read_windows_error", L"The file could not be read (Windows error {1}).", std::to_wstring(e)));
			return false;
		}
		struct Closer { HANDLE h; ~Closer() { ::CloseHandle(h); } } closer{ h };
		LARGE_INTEGER size = {};
		if (!::GetFileSizeEx(h, &size)) { st.Set(Error::ReadFailed, Loc::T("office.the_size_of_the_file_could_not_be_read", L"The size of the file could not be read.")); return false; }
		if (pWriteTime) { FILETIME c, a; if (!::GetFileTime(h, &c, &a, pWriteTime)) *pWriteTime = FILETIME(); }
		if (size.QuadPart == 0) { st.Set(Error::Empty, Loc::T("office.the_file_is_empty", L"The file is empty.")); return false; }
		if (static_cast<uint64_t>(size.QuadPart) > maxBytes)
		{
			st.Set(Error::FileTooLarge, Loc::W("office.the_file_is_the_office_viewer_opens_files_up", L"The file is {1}. The Office viewer opens files up to {2} (Settings > Viewers and Tools).", SizeText(size.QuadPart), SizeText(maxBytes)));
			return false;
		}
		try { out.resize(static_cast<size_t>(size.QuadPart)); }
		catch (const std::bad_alloc&) { st.Set(Error::OutOfMemory, Loc::T("office.there_is_not_enough_memory_to_open_the_file", L"There is not enough memory to open the file.")); return false; }
		size_t done = 0;
		while (done < out.size())
		{
			const DWORD chunk = static_cast<DWORD>((std::min)(out.size() - done, static_cast<size_t>(16u * 1024 * 1024)));
			DWORD got = 0;
			if (!::ReadFile(h, &out[done], chunk, &got, nullptr)) { st.Set(Error::ReadFailed, Loc::T("office.the_file_could_not_be_read", L"The file could not be read.")); out.clear(); return false; }
			if (got == 0) break;   // shorter than its size (changed meanwhile)
			done += got;
		}
		out.resize(done);
		return true;
	}

	// ==================================================================================================== text

	std::string ToUtf8(const std::wstring& s)
	{
		if (s.empty()) return std::string();
		const int n = ::WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
		std::string out(n > 0 ? n : 0, '\0');
		if (n > 0) ::WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n, nullptr, nullptr);
		return out;
	}

	std::wstring FromUtf8(const std::string& s)
	{
		if (s.empty()) return std::wstring();
		const int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
		std::wstring out(n > 0 ? n : 0, L'\0');
		if (n > 0) ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n);
		return out;
	}

	std::string HtmlEscape(const std::wstring& s)
	{
		std::wstring w;
		w.reserve(s.size() + 16);
		for (wchar_t c : s)
		{
			switch (c)
			{
			case L'&': w += L"&amp;"; break;
			case L'<': w += L"&lt;"; break;
			case L'>': w += L"&gt;"; break;
			case L'"': w += L"&quot;"; break;
			case L'\'': w += L"&#39;"; break;
			default:
				if (c < 0x20 && c != L'\t' && c != L'\n') break;   // control characters are dropped
				if (c == 0xFFFE || c == 0xFFFF) break;
				w += c;
			}
		}
		return ToUtf8(w);
	}

	std::wstring Lower(std::wstring s)
	{
		for (wchar_t& c : s) c = static_cast<wchar_t>(std::towlower(c));
		return s;
	}

	std::wstring Trim(const std::wstring& s)
	{
		size_t a = 0, b = s.size();
		while (a < b && iswspace(s[a])) ++a;
		while (b > a && iswspace(s[b - 1])) --b;
		return s.substr(a, b - a);
	}

	// ===================================================================================================== XML

	const wchar_t* XmlNode::Attr(const wchar_t* key) const
	{
		for (const auto& a : attrs) if (a.first == key) return a.second.c_str();
		return nullptr;
	}

	std::wstring XmlNode::AttrOr(const wchar_t* key, const wchar_t* def) const
	{
		const wchar_t* v = Attr(key);
		return v ? std::wstring(v) : std::wstring(def);
	}

	int XmlNode::AttrInt(const wchar_t* key, int def) const
	{
		const wchar_t* v = Attr(key);
		if (!v || !*v) return def;
		wchar_t* end = nullptr;
		const long long n = wcstoll(v, &end, 10);
		if (end == v) return def;
		return static_cast<int>((std::max)(static_cast<long long>(INT_MIN), (std::min)(static_cast<long long>(INT_MAX), n)));
	}

	long long XmlNode::AttrInt64(const wchar_t* key, long long def) const
	{
		const wchar_t* v = Attr(key);
		if (!v || !*v) return def;
		wchar_t* end = nullptr;
		const long long n = wcstoll(v, &end, 10);
		return end == v ? def : n;
	}

	double XmlNode::AttrDouble(const wchar_t* key, double def) const
	{
		const wchar_t* v = Attr(key);
		if (!v || !*v) return def;
		wchar_t* end = nullptr;
		const double d = wcstod(v, &end);
		return (end == v || !std::isfinite(d)) ? def : d;
	}

	bool XmlNode::AttrBool(const wchar_t* key, bool def) const
	{
		const wchar_t* v = Attr(key);
		if (!v) return def;
		if (!_wcsicmp(v, L"1") || !_wcsicmp(v, L"true") || !_wcsicmp(v, L"on")) return true;
		if (!_wcsicmp(v, L"0") || !_wcsicmp(v, L"false") || !_wcsicmp(v, L"off") || !_wcsicmp(v, L"none")) return false;
		return def;
	}

	const XmlNode* XmlNode::Child(const wchar_t* n) const
	{
		for (const XmlNode* c : children) if (c->name == n) return c;
		return nullptr;
	}

	const XmlNode* XmlNode::Path(std::initializer_list<const wchar_t*> names) const
	{
		const XmlNode* p = this;
		for (const wchar_t* n : names) { p = p->Child(n); if (!p) return nullptr; }
		return p;
	}

	std::wstring XmlNode::AllText() const
	{
		std::wstring s = text;
		std::vector<const XmlNode*> stack(children.rbegin(), children.rend());
		while (!stack.empty())
		{
			const XmlNode* n = stack.back();
			stack.pop_back();
			s += n->text;
			for (auto it = n->children.rbegin(); it != n->children.rend(); ++it) stack.push_back(*it);
		}
		return s;
	}

	namespace
	{
		bool CreateReader(const std::string& bytes, const Limits& limits, ComPtr<IXmlReader>& reader, ComPtr<IStream>& stream, Status& st)
		{
			if (bytes.size() > 0xFFFFFFF0ull) { st.Set(Error::LimitExceeded, Loc::T("office.a_part_of_the_document_is_too_large", L"A part of the document is too large.")); return false; }
			stream.Attach(::SHCreateMemStream(reinterpret_cast<const BYTE*>(bytes.data()), static_cast<UINT>(bytes.size())));
			if (!stream) { st.Set(Error::OutOfMemory, Loc::T("office.there_is_not_enough_memory_to_read_the", L"There is not enough memory to read the document.")); return false; }
			if (FAILED(::CreateXmlReader(__uuidof(IXmlReader), reinterpret_cast<void**>(reader.GetAddressOf()), nullptr)))
			{
				st.Set(Error::Corrupt, Loc::T("office.the_xml_reader_of_windows_is_not_available", L"The XML reader of Windows is not available."));
				return false;
			}
			reader->SetProperty(XmlReaderProperty_DtdProcessing, DtdProcessing_Prohibit);   // no DTD: no entities, no external files
			reader->SetProperty(XmlReaderProperty_MaxElementDepth, limits.maxXmlDepth);
			reader->SetProperty(XmlReaderProperty_MaxEntityExpansion, 1000);
			if (FAILED(reader->SetInput(stream.Get()))) { st.Set(Error::Corrupt, Loc::T("office.the_document_contains_invalid_xml", L"The document contains invalid XML.")); return false; }
			return true;
		}

		std::wstring XmlFailure(HRESULT hr)
		{
			if (hr == static_cast<HRESULT>(0xC00CEE3B) || hr == static_cast<HRESULT>(0xC00CEE3A))   // DTD prohibited
				return Loc::T("office.the_document_contains_a_dtd_declaration_which", L"The document contains a DTD declaration, which is not allowed in Office documents (a possible XML entity attack).");
			if (hr == static_cast<HRESULT>(0xC00CEE1B) || hr == static_cast<HRESULT>(0xC00CEE2F))   // depth, entity expansion
				return Loc::T("office.the_documents_xml_is_nested_too_deeply", L"The document's XML is nested too deeply.");
			wchar_t code[16];
			swprintf_s(code, L"0x%08X", static_cast<unsigned>(hr));
			return Loc::W("office.invalid_xml", L"The document contains invalid XML (error {1}).", code);
		}

		std::wstring AttributeKey(IXmlReader* reader)
		{
			const wchar_t* local = nullptr;
			const wchar_t* ns = nullptr;
			reader->GetLocalName(&local, nullptr);
			reader->GetNamespaceUri(&ns, nullptr);
			std::wstring key = local ? local : L"";
			if (ns && (!wcscmp(ns, NS_REL) || !wcscmp(ns, NS_REL_STRICT))) key = L"r:" + key;
			return key;
		}

		bool ReadAttributes(IXmlReader* reader, std::vector<std::pair<std::wstring, std::wstring>>& attrs)
		{
			attrs.clear();
			HRESULT hr = reader->MoveToFirstAttribute();
			while (hr == S_OK)
			{
				const wchar_t* ns = nullptr;
				reader->GetNamespaceUri(&ns, nullptr);
				const wchar_t* prefix = nullptr;
				reader->GetPrefix(&prefix, nullptr);
				const wchar_t* local = nullptr;
				reader->GetLocalName(&local, nullptr);
				const bool bDeclaration = (ns && !wcscmp(ns, NS_XMLNS)) || (prefix && !wcscmp(prefix, L"xmlns")) || (local && !wcscmp(local, L"xmlns") && (!prefix || !*prefix));
				if (!bDeclaration)
				{
					const wchar_t* value = nullptr;
					reader->GetValue(&value, nullptr);
					attrs.emplace_back(AttributeKey(reader), value ? value : L"");
				}
				hr = reader->MoveToNextAttribute();
			}
			reader->MoveToElement();
			return true;
		}
	}

	bool ParseXml(const std::string& bytes, XmlDocument& doc, const Limits& limits, Status& st, const CancelFlag& cancel)
	{
		ComPtr<IXmlReader> reader;
		ComPtr<IStream> stream;
		if (!CreateReader(bytes, limits, reader, stream, st)) return false;
		struct Frame { XmlNode* target; bool skip; bool alternate; bool choiceTaken; };
		std::vector<Frame> stack;
		stack.reserve(64);
		XmlNodeType type;
		HRESULT hr;
		unsigned long long nCount = 0;
		while ((hr = reader->Read(&type)) == S_OK)
		{
			if ((++nCount & 0x3FFF) == 0 && IsCancelled(cancel)) { st.Set(Error::Cancelled, Loc::T("common.cancelled", L"Cancelled.")); return false; }
			if (type == XmlNodeType_Element)
			{
				const bool bEmpty = reader->IsEmptyElement() != FALSE;
				const wchar_t* local = nullptr;
				const wchar_t* ns = nullptr;
				reader->GetLocalName(&local, nullptr);
				reader->GetNamespaceUri(&ns, nullptr);
				const bool bMc = ns && !wcscmp(ns, NS_MC);
				Frame frame = { stack.empty() ? nullptr : stack.back().target, false, false, false };
				if (!stack.empty() && stack.back().skip) frame.skip = true;
				else if (bMc && !wcscmp(local, L"AlternateContent")) frame.alternate = true;
				else if (bMc && !wcscmp(local, L"Choice"))
				{
					if (!stack.empty() && stack.back().alternate && !stack.back().choiceTaken) stack.back().choiceTaken = true;
					else frame.skip = true;
				}
				else if (bMc && !wcscmp(local, L"Fallback"))
				{
					if (!stack.empty() && stack.back().alternate && stack.back().choiceTaken) frame.skip = true;
				}
				else
				{
					if (doc.NodeCount() >= limits.maxXmlNodes)
					{
						st.Set(Error::LimitExceeded, Loc::W("office.a_part_of_the_document_has_more_than_xml", L"A part of the document has more than {1} XML elements.", std::to_wstring(limits.maxXmlNodes)));
						return false;
					}
					XmlNode* node = doc.NewNode();
					node->name = local ? local : L"";
					ReadAttributes(reader.Get(), node->attrs);
					if (frame.target)
					{
						// whitespace before the first child element is not content
						if (frame.target->children.empty() && !frame.target->text.empty() && Trim(frame.target->text).empty()) frame.target->text.clear();
						frame.target->children.push_back(node);
					}
					else if (!doc.Root()) doc.SetRoot(node);
					frame.target = node;
				}
				if (!bEmpty) stack.push_back(frame);
			}
			else if (type == XmlNodeType_EndElement)
			{
				if (!stack.empty()) stack.pop_back();
			}
			else if (type == XmlNodeType_Text || type == XmlNodeType_CDATA || type == XmlNodeType_Whitespace)
			{
				if (stack.empty() || stack.back().skip || !stack.back().target) continue;
				XmlNode* target = stack.back().target;
				if (type == XmlNodeType_Whitespace && !target->children.empty()) continue;
				const wchar_t* value = nullptr;
				UINT n = 0;
				reader->GetValue(&value, &n);
				if (value) target->text.append(value, n);
			}
			else if (type == XmlNodeType_DocumentType)
			{
				st.Set(Error::Corrupt, XmlFailure(static_cast<HRESULT>(0xC00CEE3B)));
				return false;
			}
		}
		if (FAILED(hr)) { st.Set(Error::Corrupt, XmlFailure(hr)); return false; }
		if (!doc.Root()) { st.Set(Error::Corrupt, Loc::T("office.a_part_of_the_document_is_empty", L"A part of the document is empty.")); return false; }
		return true;
	}

	struct XmlStream::Impl
	{
		ComPtr<IXmlReader> reader;
		ComPtr<IStream> stream;
		bool ok = false;
	};

	XmlStream::XmlStream(const std::string& bytes, const Limits& limits) : m_impl(new Impl), m_maxDepth(limits.maxXmlDepth)
	{
		Status st;
		m_impl->ok = CreateReader(bytes, limits, m_impl->reader, m_impl->stream, st);
		if (!m_impl->ok) m_error = st.detail;
	}

	XmlStream::~XmlStream() {}

	const wchar_t* XmlStream::Attr(const wchar_t* key) const
	{
		for (const auto& a : m_attrs) if (a.first == key) return a.second.c_str();
		return nullptr;
	}

	XmlStream::Event XmlStream::Next()
	{
		if (!m_impl->ok) return Failed;
		if (m_pendingEnd)
		{
			m_pendingEnd = false;
			m_name = m_stack.empty() ? std::wstring() : m_stack.back();
			if (!m_stack.empty()) m_stack.pop_back();
			m_depth = static_cast<int>(m_stack.size());
			return End;
		}
		XmlNodeType type;
		HRESULT hr;
		while ((hr = m_impl->reader->Read(&type)) == S_OK)
		{
			if (type == XmlNodeType_Element)
			{
				const wchar_t* local = nullptr;
				m_impl->reader->GetLocalName(&local, nullptr);
				m_name = local ? local : L"";
				const bool bEmpty = m_impl->reader->IsEmptyElement() != FALSE;
				ReadAttributes(m_impl->reader.Get(), m_attrs);
				m_stack.push_back(m_name);
				m_depth = static_cast<int>(m_stack.size());
				if (bEmpty) m_pendingEnd = true;
				return Start;
			}
			if (type == XmlNodeType_EndElement)
			{
				m_name = m_stack.empty() ? std::wstring() : m_stack.back();
				if (!m_stack.empty()) m_stack.pop_back();
				m_depth = static_cast<int>(m_stack.size());
				return End;
			}
			if (type == XmlNodeType_Text || type == XmlNodeType_CDATA || type == XmlNodeType_Whitespace)
			{
				const wchar_t* value = nullptr;
				UINT n = 0;
				m_impl->reader->GetValue(&value, &n);
				m_value.assign(value ? value : L"", n);
				return Text;
			}
			if (type == XmlNodeType_DocumentType) { m_error = XmlFailure(static_cast<HRESULT>(0xC00CEE3B)); m_impl->ok = false; return Failed; }
		}
		if (FAILED(hr)) { m_error = XmlFailure(hr); m_impl->ok = false; return Failed; }
		return Done;
	}

	// ================================================================================================= package

	struct Package::Zip
	{
		mz_zip_archive archive;
		bool open = false;
		Zip() { memset(&archive, 0, sizeof(archive)); }
		~Zip() { if (open) mz_zip_reader_end(&archive); }
	};

	Package::~Package() {}

	std::string Package::Normalize(const std::string& part)
	{
		std::string out;
		out.reserve(part.size());
		for (size_t i = 0; i < part.size(); ++i)
		{
			char c = part[i];
			if (c == '%' && i + 2 < part.size() && HexDigit(part[i + 1]) >= 0 && HexDigit(part[i + 2]) >= 0)
			{
				c = static_cast<char>(HexDigit(part[i + 1]) * 16 + HexDigit(part[i + 2]));
				i += 2;
			}
			if (c == '\\') c = '/';
			out += c;
		}
		while (!out.empty() && out[0] == '/') out.erase(0, 1);
		return LowerA(out);
	}

	std::string Package::ResolveTarget(const std::string& sourcePart, const std::string& target)
	{
		std::string t = target;
		const size_t hash = t.find('#');
		if (hash != std::string::npos) t.erase(hash);
		if (t.empty()) return std::string();
		std::vector<std::string> parts;
		if (t[0] != '/')
		{
			const std::string src = Normalize(sourcePart);
			const size_t slash = src.find_last_of('/');
			if (slash != std::string::npos)
			{
				size_t start = 0;
				const std::string dir = src.substr(0, slash);
				while (start <= dir.size())
				{
					size_t end = dir.find('/', start);
					if (end == std::string::npos) end = dir.size();
					if (end > start) parts.push_back(dir.substr(start, end - start));
					start = end + 1;
				}
			}
		}
		const std::string norm = Normalize(t);
		size_t start = 0;
		while (start <= norm.size())
		{
			size_t end = norm.find('/', start);
			if (end == std::string::npos) end = norm.size();
			const std::string seg = norm.substr(start, end - start);
			if (seg == "..") { if (parts.empty()) return std::string(); parts.pop_back(); }   // leaves the package
			else if (!seg.empty() && seg != ".")
			{
				if (seg.find(':') != std::string::npos) return std::string();
				parts.push_back(seg);
			}
			start = end + 1;
		}
		std::string out;
		for (size_t i = 0; i < parts.size(); ++i) { if (i) out += '/'; out += parts[i]; }
		return out;
	}

	std::shared_ptr<Package> Package::Open(std::string bytes, const Limits& limits, Status& st)
	{
		std::shared_ptr<Package> p(new Package());
		p->m_limits = limits;
		p->m_bytes.swap(bytes);
		p->m_zip.reset(new Zip());
		if (!mz_zip_reader_init_mem(&p->m_zip->archive, p->m_bytes.data(), p->m_bytes.size(), 0))
		{
			st.Set(Error::Corrupt, Loc::T("office.the_file_is_damaged_its_zip_structure_cannot", L"The file is damaged: its ZIP structure cannot be read."));
			return nullptr;
		}
		p->m_zip->open = true;
		const mz_uint count = mz_zip_reader_get_num_files(&p->m_zip->archive);
		if (count > limits.maxEntries)
		{
			st.Set(Error::LimitExceeded, Loc::W("office.the_package_contains_files_the_limit_is", L"The package contains {1} files (the limit is {2}).", std::to_wstring(count), std::to_wstring(limits.maxEntries)));
			return nullptr;
		}
		for (mz_uint i = 0; i < count; ++i)
		{
			mz_zip_archive_file_stat stat;
			if (!mz_zip_reader_file_stat(&p->m_zip->archive, i, &stat)) continue;
			if (stat.m_is_directory) continue;
			const std::string name = stat.m_filename;
			// names that would leave a folder if extracted: never used (the viewer extracts nothing to disk anyway)
			const bool bSuspicious = name.empty() || name[0] == '/' || name[0] == '\\' || name.find(':') != std::string::npos
				|| name.find("../") != std::string::npos || name.find("..\\") != std::string::npos || name == ".." || name.find('\0') != std::string::npos;
			if (bSuspicious) { ++p->m_nSuspicious; continue; }
			const std::string key = Normalize(name);
			if (p->m_index.count(key)) { ++p->m_nSuspicious; continue; }   // duplicate name: the first one counts
			p->m_index[key] = i;
			p->m_names.push_back(name);
			const std::string lower = LowerA(name);
			if (lower.find("vbaproject") != std::string::npos || lower.find("activex") != std::string::npos) p->m_bMacros = true;
			if (lower.find("_xmlsignatures/") != std::string::npos) p->m_bSignature = true;
		}
		if (!p->LoadContentTypes(st)) return nullptr;
		// the main part
		for (const Relationship& r : p->Relationships(std::string()))
		{
			if (!r.external && r.type == "officeDocument" && p->Exists(r.target)) { p->m_main = r.target; break; }
		}
		if (p->m_main.empty())
		{
			for (const char* guess : { "word/document.xml", "xl/workbook.xml", "ppt/presentation.xml" })
				if (p->Exists(guess)) { p->m_main = guess; break; }
		}
		if (p->m_main.empty())
		{
			st.Set(Error::NotPackage, Loc::T("office.the_file_is_a_zip_archive_but_not_a", L"The file is a ZIP archive but not a Word, Excel or PowerPoint document."));
			return nullptr;
		}
		const std::string type = LowerA(p->ContentType(p->m_main));
		if (type.find("sheet.binary") != std::string::npos)
		{
			st.Set(Error::WrongKind, Loc::T("office.excel_binary_workbooks_xlsb_are_not_supported", L"Excel binary workbooks (.xlsb) are not supported."));
			return nullptr;
		}
		if (type.find("wordprocessingml") != std::string::npos || type.find("ms-word") != std::string::npos) p->m_kind = Kind::Word;
		else if (type.find("spreadsheetml") != std::string::npos || type.find("ms-excel") != std::string::npos) p->m_kind = Kind::Excel;
		else if (type.find("presentationml") != std::string::npos || type.find("ms-powerpoint") != std::string::npos) p->m_kind = Kind::PowerPoint;
		else if (p->m_main.compare(0, 5, "word/") == 0) p->m_kind = Kind::Word;
		else if (p->m_main.compare(0, 3, "xl/") == 0) p->m_kind = Kind::Excel;
		else if (p->m_main.compare(0, 4, "ppt/") == 0) p->m_kind = Kind::PowerPoint;
		if (type.find("macroenabled") != std::string::npos) p->m_bMacros = true;
		if (p->m_kind == Kind::Unknown)
		{
			st.Set(Error::NotPackage, Loc::T("office.the_file_is_a_package_of_an_unknown_kind", L"The file is a package of an unknown kind (not a Word, Excel or PowerPoint document)."));
			return nullptr;
		}
		return p;
	}

	bool Package::Exists(const std::string& part) const { return m_index.count(Normalize(part)) != 0; }

	bool Package::Read(const std::string& part, std::string& out, Status& st, uint64_t maxBytes)
	{
		out.clear();
		auto it = m_index.find(Normalize(part));
		if (it == m_index.end()) { st.Set(Error::MissingPart, Loc::W("office.a_part_of_the_document_is_missing", L"A part of the document is missing ({1}).", FromUtf8(part))); return false; }
		if (maxBytes == 0) maxBytes = m_limits.maxPartBytes;
		std::lock_guard<std::mutex> lock(m_mutex);
		mz_zip_archive_file_stat stat;
		if (!mz_zip_reader_file_stat(&m_zip->archive, it->second, &stat)) { st.Set(Error::Corrupt, Loc::T("office.the_file_is_damaged_a_zip_entry_cannot_be", L"The file is damaged (a ZIP entry cannot be read).")); return false; }
		if (stat.m_is_encrypted) { st.Set(Error::Encrypted, Loc::T("office.a_part_of_the_document_is_encrypted", L"A part of the document is encrypted.")); return false; }
		if (stat.m_uncomp_size > maxBytes)
		{
			st.Set(Error::LimitExceeded, Loc::W("office.a_part_of_the_document_is_when_uncompressed", L"A part of the document is {1} when uncompressed (the limit is {2}).", SizeText(stat.m_uncomp_size), SizeText(maxBytes)));
			return false;
		}
		if (stat.m_uncomp_size > 1024 * 1024 && (stat.m_comp_size == 0 || stat.m_uncomp_size / (std::max<uint64_t>)(1, stat.m_comp_size) > m_limits.maxRatio))
		{
			st.Set(Error::LimitExceeded, Loc::W("office.a_part_of_the_document_is_compressed_more", L"A part of the document is compressed more than {1} times (a possible ZIP bomb).", std::to_wstring(m_limits.maxRatio)));
			return false;
		}
		if (m_nInflated + stat.m_uncomp_size > m_limits.maxTotalBytes)
		{
			st.Set(Error::LimitExceeded, Loc::W("office.the_document_expands_to_more_than_of_data", L"The document expands to more than {1} of data.", SizeText(m_limits.maxTotalBytes)));
			return false;
		}
		mz_zip_reader_extract_iter_state* iter = mz_zip_reader_extract_iter_new(&m_zip->archive, it->second, 0);
		if (!iter) { st.Set(Error::Corrupt, Loc::T("office.the_file_is_damaged_a_part_cannot_be", L"The file is damaged (a part cannot be decompressed).")); return false; }
		try { out.reserve(static_cast<size_t>(stat.m_uncomp_size)); }
		catch (const std::bad_alloc&) { mz_zip_reader_extract_iter_free(iter); st.Set(Error::OutOfMemory, Loc::T("office.there_is_not_enough_memory_to_read_the", L"There is not enough memory to read the document.")); return false; }
		char buffer[64 * 1024];
		bool bTooLarge = false;
		for (;;)
		{
			const size_t n = mz_zip_reader_extract_iter_read(iter, buffer, sizeof(buffer));
			if (n == 0) break;
			if (out.size() + n > stat.m_uncomp_size) { bTooLarge = true; break; }   // more data than declared
			out.append(buffer, n);
		}
		const bool bOk = mz_zip_reader_extract_iter_free(iter) != MZ_FALSE;
		if (bTooLarge || !bOk || out.size() != stat.m_uncomp_size)
		{
			out.clear();
			st.Set(Error::Corrupt, Loc::T("office.the_file_is_damaged_a_part_does_not", L"The file is damaged (a part does not decompress correctly)."));
			return false;
		}
		m_nInflated += out.size();
		return true;
	}

	bool Package::ReadXml(const std::string& part, XmlDocument& doc, Status& st, const CancelFlag& cancel)
	{
		std::string bytes;
		if (!Read(part, bytes, st)) return false;
		return ParseXml(bytes, doc, m_limits, st, cancel);
	}

	bool Package::LoadContentTypes(Status& st)
	{
		XmlDocument doc;
		Status local;
		if (!ReadXml("[Content_Types].xml", doc, local))
		{
			if (local.error == Error::MissingPart) return true;   // tolerated: kinds are guessed from part names
			st.Set(local.error, local.detail);
			return false;
		}
		for (const XmlNode* n : doc.Root()->children)
		{
			if (n->name == L"Default") m_defaults[LowerA(ToUtf8(n->AttrOr(L"Extension")))] = ToUtf8(n->AttrOr(L"ContentType"));
			else if (n->name == L"Override") m_overrides[Normalize(ToUtf8(n->AttrOr(L"PartName")))] = ToUtf8(n->AttrOr(L"ContentType"));
		}
		return true;
	}

	std::string Package::ContentType(const std::string& part) const
	{
		const std::string key = Normalize(part);
		auto o = m_overrides.find(key);
		if (o != m_overrides.end()) return o->second;
		const size_t dot = key.find_last_of('.');
		if (dot != std::string::npos)
		{
			auto d = m_defaults.find(key.substr(dot + 1));
			if (d != m_defaults.end()) return d->second;
		}
		return std::string();
	}

	bool Package::LoadRelationships(const std::string& sourcePart, std::vector<Relationship>& out)
	{
		std::string relsPart;
		if (sourcePart.empty()) relsPart = "_rels/.rels";
		else
		{
			const std::string src = Normalize(sourcePart);
			const size_t slash = src.find_last_of('/');
			relsPart = (slash == std::string::npos ? std::string() : src.substr(0, slash + 1)) + "_rels/" + (slash == std::string::npos ? src : src.substr(slash + 1)) + ".rels";
		}
		if (!Exists(relsPart)) return true;
		XmlDocument doc;
		Status st;
		if (!ReadXml(relsPart, doc, st)) return false;
		for (const XmlNode* n : doc.Root()->children)
		{
			if (n->name != L"Relationship") continue;
			Relationship r;
			r.id = ToUtf8(n->AttrOr(L"Id"));
			const std::string type = ToUtf8(n->AttrOr(Loc::T("common.type", L"Type")));
			const size_t slash = type.find_last_of('/');
			r.type = slash == std::string::npos ? type : type.substr(slash + 1);
			r.external = _wcsicmp(n->AttrOr(L"TargetMode").c_str(), L"External") == 0;
			const std::string target = ToUtf8(n->AttrOr(L"Target"));
			if (r.external) r.target = target;
			else
			{
				r.target = ResolveTarget(sourcePart, target);
				if (r.target.empty()) { ++m_nSuspicious; continue; }   // points outside the package
			}
			out.push_back(r);
		}
		return true;
	}

	std::vector<Relationship> Package::Relationships(const std::string& sourcePart)
	{
		const std::string key = Normalize(sourcePart);
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			auto it = m_rels.find(key);
			if (it != m_rels.end()) return it->second;
		}
		std::vector<Relationship> rels;
		LoadRelationships(sourcePart, rels);   // a damaged .rels part: no relationships
		std::lock_guard<std::mutex> lock(m_mutex);
		m_rels[key] = rels;
		return rels;
	}

	bool Package::FindRelationship(const std::string& sourcePart, const std::string& id, Relationship& out)
	{
		for (const Relationship& r : Relationships(sourcePart)) if (r.id == id) { out = r; return true; }
		return false;
	}

	std::vector<Relationship> Package::RelationshipsOfType(const std::string& sourcePart, const char* type)
	{
		std::vector<Relationship> out;
		for (const Relationship& r : Relationships(sourcePart)) if (r.type == type) out.push_back(r);
		return out;
	}

	std::shared_ptr<Package> OpenDocumentFile(const std::wstring& path, const Limits& limits, Status& st, FILETIME* pWriteTime, uint64_t* pFileSize)
	{
		std::string bytes;
		if (!ReadWholeFile(path, limits.maxFileBytes, bytes, st, pWriteTime)) return nullptr;
		if (pFileSize) *pFileSize = bytes.size();
		return OpenDocumentBytes(std::move(bytes), path, limits, st);
	}

	std::shared_ptr<Package> OpenDocumentBytes(std::string&& bytes, const std::wstring& path, const Limits& limits, Status& st)
	{
		switch (DetectContainer(bytes.data(), bytes.size()))
		{
		case Container::Empty:
			st.Set(Error::Empty, Loc::T("office.the_file_is_empty", L"The file is empty."));
			return nullptr;
		case Container::Cfb:
			if (CfbHasStream(bytes, L"EncryptedPackage") || CfbHasStream(bytes, L"EncryptionInfo"))
				st.Set(Error::Encrypted, Loc::T("office.the_document_is_protected_with_a_password", L"The document is protected with a password. VinaText cannot open encrypted Office documents."));
			else
			{
				const Kind legacy = LegacyKindFromPath(path);
				const wchar_t* name = legacy == Kind::Word ? L"Word 97-2003 (.doc)" : legacy == Kind::Excel ? L"Excel 97-2003 (.xls)" : legacy == Kind::PowerPoint ? L"PowerPoint 97-2003 (.ppt)" : Loc::T("office.office_97_2003", L"Office 97-2003");
				st.Set(Error::LegacyFormat, Loc::W("office.the_document_uses_the_older_format_which", L"The document uses the older {1} format, which VinaText does not display. Save it in the newer format (.docx, .xlsx or .pptx) with an Office program to view it here.", name));
			}
			return nullptr;
		case Container::Other:
			st.Set(Error::NotPackage, Loc::T("office.the_file_is_not_a_word_excel_or_powerpoint", L"The file is not a Word, Excel or PowerPoint document (its content is not an Office package)."));
			return nullptr;
		default:
			break;
		}
		return Package::Open(std::move(bytes), limits, st);
	}

	Properties ReadProperties(Package& package)
	{
		Properties p;
		for (const Relationship& r : package.Relationships(std::string()))
		{
			if (r.external) continue;
			XmlDocument doc;
			Status st;
			if (r.type == "core-properties" || r.type == "metadata/core-properties")
			{
				if (!package.ReadXml(r.target, doc, st)) continue;
				for (const XmlNode* n : doc.Root()->children)
				{
					const std::wstring v = Trim(n->AllText());
					if (n->name == L"title") p.title = v;
					else if (n->name == L"subject") p.subject = v;
					else if (n->name == L"creator") p.creator = v;
					else if (n->name == L"lastModifiedBy") p.lastModifiedBy = v;
					else if (n->name == L"created") p.created = v;
					else if (n->name == L"modified") p.modified = v;
				}
			}
			else if (r.type == "extended-properties")
			{
				if (!package.ReadXml(r.target, doc, st)) continue;
				for (const XmlNode* n : doc.Root()->children)
				{
					const std::wstring v = Trim(n->AllText());
					if (n->name == L"Application") p.application = v;
					else if (n->name == L"Company") p.company = v;
					else if (n->name == L"Pages") p.pages = _wtoi(v.c_str());
					else if (n->name == L"Words") p.words = _wtoi(v.c_str());
					else if (n->name == L"Slides") p.slides = _wtoi(v.c_str());
				}
			}
		}
		return p;
	}

	// ================================================================================================== colors

	bool ParseHexColor(const std::wstring& s, Rgba& out)
	{
		std::wstring h = s;
		if (h.size() == 8) h = h.substr(2);   // AARRGGBB: Excel stores FF in the alpha byte; it is ignored like Excel does
		if (h.size() != 6) return false;
		int v[6];
		for (int i = 0; i < 6; ++i)
		{
			const wchar_t c = h[i];
			if (c >= L'0' && c <= L'9') v[i] = c - L'0';
			else if (c >= L'a' && c <= L'f') v[i] = c - L'a' + 10;
			else if (c >= L'A' && c <= L'F') v[i] = c - L'A' + 10;
			else return false;
		}
		out.r = static_cast<uint8_t>(v[0] * 16 + v[1]);
		out.g = static_cast<uint8_t>(v[2] * 16 + v[3]);
		out.b = static_cast<uint8_t>(v[4] * 16 + v[5]);
		out.a = 255;
		return true;
	}

	std::string CssColor(const Rgba& c)
	{
		char buffer[48];
		if (c.a >= 255) sprintf_s(buffer, "#%02x%02x%02x", c.r, c.g, c.b);
		else sprintf_s(buffer, "rgba(%d,%d,%d,%.3f)", c.r, c.g, c.b, c.a / 255.0);
		return buffer;
	}

	Theme ReadTheme(Package& package, const std::string& themePart)
	{
		Theme t;
		// Office defaults (used when the theme is missing)
		const struct { const wchar_t* name; const wchar_t* hex; } defaults[] = {
			{ L"dk1", L"000000" }, { L"lt1", L"FFFFFF" }, { L"dk2", L"44546A" }, { L"lt2", L"E7E6E6" },
			{ L"accent1", L"4472C4" }, { L"accent2", L"ED7D31" }, { L"accent3", L"A5A5A5" }, { L"accent4", L"FFC000" },
			{ L"accent5", L"5B9BD5" }, { L"accent6", L"70AD47" }, { L"hlink", L"0563C1" }, { L"folHlink", L"954F72" } };
		for (const auto& d : defaults) { Rgba c; ParseHexColor(d.hex, c); t.colors[d.name] = c; }
		if (themePart.empty() || !package.Exists(themePart)) return t;
		XmlDocument doc;
		Status st;
		if (!package.ReadXml(themePart, doc, st)) return t;
		const XmlNode* elements = doc.Root()->Child(L"themeElements");
		if (!elements) return t;
		if (const XmlNode* scheme = elements->Child(L"clrScheme"))
		{
			for (const XmlNode* c : scheme->children)
			{
				if (c->children.empty()) continue;
				const XmlNode* v = c->children[0];
				Rgba color;
				if (v->name == L"srgbClr" && ParseHexColor(v->AttrOr(L"val"), color)) t.colors[c->name] = color;
				else if (v->name == L"sysClr" && ParseHexColor(v->AttrOr(L"lastClr"), color)) t.colors[c->name] = color;
			}
		}
		if (const XmlNode* fonts = elements->Child(L"fontScheme"))
		{
			if (const XmlNode* major = fonts->Child(L"majorFont"))
			{
				if (const XmlNode* l = major->Child(L"latin")) if (!l->AttrOr(L"typeface").empty()) t.majorLatin = l->AttrOr(L"typeface");
				if (const XmlNode* e = major->Child(L"ea")) t.majorEastAsia = e->AttrOr(L"typeface");
			}
			if (const XmlNode* minor = fonts->Child(L"minorFont"))
			{
				if (const XmlNode* l = minor->Child(L"latin")) if (!l->AttrOr(L"typeface").empty()) t.minorLatin = l->AttrOr(L"typeface");
				if (const XmlNode* e = minor->Child(L"ea")) t.minorEastAsia = e->AttrOr(L"typeface");
			}
		}
		t.loaded = true;
		return t;
	}

	Rgba ApplyColorTransforms(Rgba c, const XmlNode* colorNode)
	{
		if (!colorNode) return c;
		for (const XmlNode* m : colorNode->children)
		{
			const double v = m->AttrDouble(L"val", 100000) / 100000.0;
			if (m->name == L"alpha") c.a = static_cast<uint8_t>((std::max)(0.0, (std::min)(1.0, v)) * 255 + 0.5);
			else if (m->name == L"lumMod" || m->name == L"lumOff" || m->name == L"satMod")
			{
				double h, s, l;
				RgbToHsl(c, h, s, l);
				if (m->name == L"lumMod") l *= v;
				else if (m->name == L"lumOff") l += v;
				else s *= v;
				c = HslToRgb(h, s, l, c.a);
			}
			else if (m->name == L"tint")
			{
				c.r = static_cast<uint8_t>(255 - (255 - c.r) * v);
				c.g = static_cast<uint8_t>(255 - (255 - c.g) * v);
				c.b = static_cast<uint8_t>(255 - (255 - c.b) * v);
			}
			else if (m->name == L"shade")
			{
				c.r = static_cast<uint8_t>(c.r * v);
				c.g = static_cast<uint8_t>(c.g * v);
				c.b = static_cast<uint8_t>(c.b * v);
			}
		}
		return c;
	}

	Rgba ApplyTint(Rgba c, double tint)
	{
		if (tint == 0) return c;
		double h, s, l;
		RgbToHsl(c, h, s, l);
		l = tint < 0 ? l * (1 + tint) : l * (1 - tint) + tint;
		return HslToRgb(h, s, l, c.a);
	}

	// ================================================================================================== images

	bool ImageSize(const std::string& bytes, uint32_t& width, uint32_t& height)
	{
		const unsigned char* p = reinterpret_cast<const unsigned char*>(bytes.data());
		const size_t n = bytes.size();
		width = height = 0;
		if (n >= 24 && p[0] == 0x89 && p[1] == 'P' && p[2] == 'N' && p[3] == 'G') { width = BE32(p + 16); height = BE32(p + 20); return true; }
		if (n >= 10 && p[0] == 'G' && p[1] == 'I' && p[2] == 'F') { width = LE16(p + 6); height = LE16(p + 8); return true; }
		if (n >= 26 && p[0] == 'B' && p[1] == 'M')
		{
			width = LE32(p + 18);
			const int32_t h = static_cast<int32_t>(LE32(p + 22));
			height = static_cast<uint32_t>(h < 0 ? -static_cast<int64_t>(h) : h);
			return true;
		}
		if (n >= 4 && p[0] == 0xFF && p[1] == 0xD8)
		{
			size_t i = 2;
			while (i + 9 < n)
			{
				if (p[i] != 0xFF) { ++i; continue; }
				const unsigned char marker = p[i + 1];
				if (marker == 0xD8 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7) || marker == 0xFF) { i += marker == 0xFF ? 1 : 2; continue; }
				const uint16_t len = BE16(p + i + 2);
				if (marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC)
				{
					height = BE16(p + i + 5);
					width = BE16(p + i + 7);
					return true;
				}
				if (len < 2) return false;
				i += 2 + len;
			}
			return false;
		}
		if (n >= 30 && !memcmp(p, "RIFF", 4) && !memcmp(p + 8, "WEBP", 4))
		{
			if (!memcmp(p + 12, "VP8X", 4)) { width = 1 + (p[24] | (p[25] << 8) | (p[26] << 16)); height = 1 + (p[27] | (p[28] << 8) | (p[29] << 16)); return true; }
			if (!memcmp(p + 12, "VP8 ", 4)) { width = LE16(p + 26) & 0x3FFF; height = LE16(p + 28) & 0x3FFF; return true; }
			if (!memcmp(p + 12, "VP8L", 4)) { const uint32_t b = LE32(p + 21); width = 1 + (b & 0x3FFF); height = 1 + ((b >> 14) & 0x3FFF); return true; }
		}
		return false;
	}

	std::string ImageMimeType(const std::string& bytes)
	{
		const unsigned char* p = reinterpret_cast<const unsigned char*>(bytes.data());
		const size_t n = bytes.size();
		if (n >= 8 && p[0] == 0x89 && p[1] == 'P' && p[2] == 'N' && p[3] == 'G') return "image/png";
		if (n >= 3 && p[0] == 0xFF && p[1] == 0xD8 && p[2] == 0xFF) return "image/jpeg";
		if (n >= 6 && !memcmp(p, "GIF8", 4)) return "image/gif";
		if (n >= 2 && p[0] == 'B' && p[1] == 'M') return "image/bmp";
		if (n >= 12 && !memcmp(p, "RIFF", 4) && !memcmp(p + 8, "WEBP", 4)) return "image/webp";
		return std::string();
	}
}
