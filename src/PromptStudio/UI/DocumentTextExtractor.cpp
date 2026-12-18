/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// The text of PDF, Word, Excel and PowerPoint files for the context of a prompt, read with the engines of the viewers.
// Runs on worker threads. All of the text or an error: text is never cut without saying so.

#include "stdafx.h"
#include "../../Localization.h"
#include "PromptStudioDoc.h"
#include "../../PdfEngine.h"
#include "../../OfficeWord.h"
#include "../../OfficeExcel.h"
#include "../../OfficeSlides.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
	constexpr size_t MAX_TEXT = 64u * 1024 * 1024;

	bool HasExtension(const std::wstring& path, const wchar_t* ext) { return _wcsicmp(::PathFindExtensionW(path.c_str()), ext) == 0; }

	bool PdfText(const std::wstring& path, std::string& text, std::string& error)
	{
		unsigned long code = 0;
		const std::shared_ptr<Pdf::Document> doc = Pdf::Document::Open(path.c_str(), std::string(), code);
		if (!doc) { error = code == 4 ? Loc::U("prompt.the_pdf_is_protected_with_a_password", L"The PDF is protected with a password.") : Loc::U("prompt.it_is_not_a_pdf_that_can_be_read", L"It is not a PDF that can be read."); return false; }
		if (!doc->CanCopyText()) { error = Loc::U("prompt.the_author_of_the_pdf_does_not_allow_copying", L"The author of the PDF does not allow copying its text."); return false; }
		bool bAny = false;
		for (int i = 0; i < doc->PageCount(); ++i)
		{
			const std::shared_ptr<const Pdf::PageText> page = Pdf::Engine::Get().Call([doc, i]() { return doc->Text(i); });
			const std::string s = page ? Prompt::Trim(Prompt::ToLf(Prompt::Narrow(page->text))) : std::string();
			bAny = bAny || !s.empty();
			text += (i ? "\n\n" : "") + std::string("[Page ") + std::to_string(i + 1) + "]\n" + s;
			if (text.size() > MAX_TEXT) { error = Loc::U("prompt.it_contains_too_much_text", L"It contains too much text."); return false; }
		}
		if (!bAny) { error = Loc::U("prompt.the_pdf_contains_no_text_it_may_be_a", L"The PDF contains no text (it may be a scan)."); return false; }
		return true;
	}

	bool WordText(const std::shared_ptr<Office::Package>& package, std::string& text, std::string& error)
	{
		Office::Word::Document d;
		Office::Status st;
		if (!Office::Word::Convert(*package, nullptr, d, st)) { error = Prompt::Narrow(st.detail); return false; }
		if (d.plainText.size() >= 4u * 1024 * 1024) { error = Loc::U("prompt.it_contains_too_much_text", L"It contains too much text."); return false; }   // the converter stops there
		text = Prompt::Trim(Prompt::ToLf(Prompt::Narrow(d.plainText)));
		return true;
	}

	bool ExcelText(const std::shared_ptr<Office::Package>& package, std::string& text, std::string& error)
	{
		using namespace Office;
		Excel::Workbook book;
		Status st;
		if (!Excel::LoadWorkbook(package, nullptr, book, st)) { error = Prompt::Narrow(st.detail); return false; }
		for (size_t i = 0; i < book.sheets.size(); ++i)
		{
			if (book.sheets[i].chartsheet) continue;
			Excel::Sheet sheet;
			Status s;
			if (!Excel::LoadSheet(book, i, nullptr, sheet, s)) { error = Prompt::Narrow(s.detail); return false; }
			if (sheet.truncated) { error = Loc::U("prompt.a_worksheet_has_too_many_cells", L"A worksheet has too many cells."); return false; }
			text += (text.empty() ? "[Sheet: " : "\n\n[Sheet: ") + Prompt::Narrow(book.sheets[i].name) + (book.sheets[i].state ? ", hidden]\n" : "]\n");
			for (const Excel::Row& row : sheet.rows)
			{
				// cells separated by tabs, as when they are copied from Excel
				std::string line;
				uint32_t column = 0;
				for (const Excel::Cell& cell : row.cells)
				{
					std::wstring value = Excel::FormatCell(book, sheet, cell).text;
					if (value.empty()) continue;
					for (wchar_t& c : value) if (c == L'\n' || c == L'\r' || c == L'\t') c = L' ';
					for (; column < cell.col; ++column) line += '\t';
					line += Prompt::Narrow(value);
				}
				if (!line.empty()) text += line + "\n";
				if (text.size() > MAX_TEXT) { error = Loc::U("prompt.it_contains_too_much_text", L"It contains too much text."); return false; }
			}
		}
		text = Prompt::Trim(text);
		return true;
	}

	bool SlidesText(const std::shared_ptr<Office::Package>& package, std::string& text, std::string& error)
	{
		using namespace Office;
		Slides::Presentation pres;
		Status st;
		if (!Slides::LoadPresentation(package, nullptr, pres, st)) { error = Prompt::Narrow(st.detail); return false; }
		for (size_t i = 0; i < pres.slides.size(); ++i)
		{
			Slides::Slide slide;
			Status s;
			if (!Slides::LoadSlide(pres, i, nullptr, slide, s)) { error = Prompt::Narrow(s.detail); return false; }
			text += (i ? "\n\n[Slide " : "[Slide ") + std::to_string(i + 1) + (slide.hidden ? ", hidden]\n" : "]\n") + Prompt::Trim(Prompt::ToLf(Prompt::Narrow(slide.Text())));
			if (!slide.notes.empty()) text += "\nNotes: " + Prompt::Trim(Prompt::ToLf(Prompt::Narrow(slide.notes)));
			if (text.size() > MAX_TEXT) { error = Loc::U("prompt.it_contains_too_much_text", L"It contains too much text."); return false; }
		}
		return true;
	}
}

namespace PromptStudio
{
	bool CanExtract(const std::wstring& path)
	{
		return HasExtension(path, L".pdf") || Office::KindFromPath(path) != Office::Kind::Unknown;
	}

	bool ExtractText(const std::wstring& path, std::string& text, std::string& error)
	{
		if (HasExtension(path, L".pdf")) return PdfText(path, text, error);
		Office::Status st;
		const std::shared_ptr<Office::Package> package = Office::OpenDocumentFile(path, Office::Limits(), st);
		if (!package) { error = Prompt::Narrow(st.detail); return false; }
		switch (Office::KindFromPath(path))
		{
		case Office::Kind::Word: return WordText(package, text, error);
		case Office::Kind::Excel: return ExcelText(package, text, error);
		case Office::Kind::PowerPoint: return SlidesText(package, text, error);
		default: error = Loc::U("prompt.this_type_of_document_cannot_be_read", L"This type of document cannot be read."); return false;
		}
	}
}
