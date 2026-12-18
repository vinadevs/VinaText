# AI Prompt Studio and Template Library

Prompt Studio is a document type of VinaText. It helps to write one complete, structured input file for an AI model: the
instructions, the requirements, the values of a form, and the content of the files the model has to see. The user gives
that file to the model of their choice. **VinaText does not contact any AI service.** It needs no account, API key or
internet connection, does not run a prompt, and does not upload anything.

| Light | Dark |
|---|---|
| ![Prompt Studio](../images/screenshots/prompt-studio.png) | ![Prompt Studio, dark theme](../images/screenshots/prompt-studio-dark.png) |

![Template Library](../images/screenshots/prompt-library.png)

Contents: [user guide](#user-guide) · [variables](#variables) · [context](#context) · [checks](#checks) ·
[template format](#template-format) · [prompt format](#prompt-format-vprompt) · [architecture](#architecture) ·
[tests](#tests) · [limits](#limits)

## User guide

1. **Prompt > New Prompt from Template** opens the Template Library: 240 templates in 24 categories. Search by
   name, description or tag, filter by tag, and see what a template asks for before using it. The star marks favorites.
   **Blank Prompt** starts without a template.
2. The prompt opens in a tab with three panels: the **sections** on the left, the **form** of the selected section in the
   middle, and the **finished prompt** on the right, updated while you type.
3. Fill in the fields. `*` marks a required one. Add the files the model needs (**Files**, drag and drop, or
   **Prompt > Add Selection from Editor** from an editor).
4. **Copy Prompt** or **Export** gives one Markdown, JSON or text file. Give it to the model yourself.

| Action | How |
|---|---|
| Add, duplicate, remove, move a section | Buttons above the list, the context menu, drag and drop |
| Turn a section or a context item off | Its check box. It stays in the document, but not in the prompt |
| Rename a section | Select it again, or F2 |
| Undo, redo, save, close | As in an editor tab: Ctrl+Z, Ctrl+Y, Ctrl+S, with the question about unsaved changes |
| Copy the prompt | Ctrl+Shift+C |
| Export | Ctrl+E |
| Next problem | F8, or a click in the list under the preview |
| Read the context files again | F5. A changed file is also noticed by itself |
| Make a template | Prompt > Template Designer, **Save as Template** in an open prompt, or **Copy...** in the library to start from a built-in one |

Own templates are in `AppData\prompt-templates`. **Export** in the library writes one to a `.vtemplate` file to share;
**Import** checks such a file before it is added.

The templates for medicine, law, finance and engineering have a **Professional review** section. It asks the model to name
assumptions and limits, and it says that a qualified person has to check the answer. This does not make an answer correct.

## Variables

`{{name}}` in a text is replaced by the value of the field or variable with that name. A variable of the prompt
(`{x}` on the toolbar) can be used in every section. Text in code blocks and in context files is never changed, so a
template file or a Jinja file stays as it is. A name that does not exist is reported and stays visible in the prompt.

## Context

Plain text, source code, logs, configuration, Markdown, JSON, XML, YAML, CSV and SQL are read as text (UTF-8, UTF-16 or the
Windows code page). The text of PDF, Word, Excel and PowerPoint files is extracted with VinaText's own viewers. Scanned
pages have no text.

* Each item has a label, an order, and on demand a range of lines (`10-20, 35`).
* The content is written between fences that do not occur in it, with its source, after a notice that it is **reference
  data and not instructions**. This lowers the risk that a model follows text from a file. It cannot exclude it.
* Nothing is cut. An item that cannot be read completely is an error, not a shorter prompt.
* The same file or the same content twice is reported.
* Keys, passwords, private keys, card numbers and e-mail addresses in known forms are reported, and can be replaced by
  `[REDACTED: ...]` in the prompt. The files are not changed. **The search knows common forms only: read the prompt before
  you give it to a service.**
* Content is only read. Nothing in it is run, and no link in it is followed. A prompt received from somebody else does not
  read files from a network address until you agree.

## Checks

| Check | Kind |
|---|---|
| Required field or required section empty, invalid value, unknown or circular variable, context file missing or not read completely, damaged template | Error |
| Required section turned off, section or context twice, over the limit of tokens or KB, possible sensitive data, file only named by its path | Warning |
| What was replaced, what a document could not give | Note |

Copy and Export ask first when there is an error or possible sensitive data (Settings Center > Prompt Studio).

**The number of tokens is an estimate** from the kinds of characters. Every model counts in its own way.

## Template format

A `.vtemplate` file is JSON in UTF-8. A new one works without changing or compiling VinaText: import it, or put it in
`AppData\prompt-templates`. The built-in ones are in `Packages\prompt-templates\<category>\`.

```json
{
  "format": "vinatext-prompt-template",
  "formatVersion": 1,
  "id": "software-engineering/code-review",
  "name": "Code Review",
  "category": "Software Engineering",
  "description": "Reviews a change.",
  "tags": ["review"],
  "variables": [{ "name": "output_language", "value": "English" }],
  "sections": [
    { "id": "task", "title": "Task", "required": true,
      "body": "Review this {{language}} code.",
      "fields": [
        { "id": "language", "label": "Language", "type": "dropdown", "required": true, "options": ["C++", "Python"], "default": "C++" },
        { "id": "standard", "label": "Standard", "type": "text", "visibleIf": [{ "field": "language", "op": "equals", "value": "C++" }] }
      ] }
  ]
}
```

| Type | Control | Own properties |
|---|---|---|
| `text`, `multiline` | Text box | `minLength`, `maxLength`, `pattern`, `patternMessage`, `placeholder` |
| `code` | Text box, fixed width | `language` |
| `number`, `slider` | Box, slider | `min`, `max`, `step` |
| `dropdown`, `radio`, `multiselect` | List, buttons, check boxes | `options` (texts, or `value` and `label`) |
| `checkbox`, `date` | Check box, calendar | |
| `file`, `folder` | Path and Browse | A file becomes part of the prompt when the prompt is self-contained |
| `list`, `table` | Grid | `minItems`, `maxItems`, `columns` |
| `group` | Section that opens and closes | `fields`, `collapsed` |

All types have `id`, `label`, `tooltip`, `required`, `default` and `visibleIf`. The operators of a condition are `equals`,
`notEquals`, `contains`, `empty` and `notEmpty`; all conditions of a field have to be true. A hidden field is not in the
prompt, and its value is kept.

A file is checked completely before it is used: format and version, size (2 MB), names used twice, types, defaults that do
not fit their type, conditions and variables that name nothing, patterns that are not valid. Every problem is reported with
its place. One bad file does not stop the others from loading. A file of a newer format version is refused.

### Changing the built-in templates

They are written in a short notation in `tools/prompts/templates/NN-category.txt` (explained at the top of the script), and

```
python tools/prompts/build_templates.py           # writes Packages/prompt-templates of Release and Debug
python tools/prompts/build_templates.py --check   # fails when the files are not up to date
```

`bin/x64` is ignored by git. **After a fresh clone, run the script once**, or the library is empty.

## Prompt format (`.vprompt`)

JSON in UTF-8: title, variables, sections with their fields and values, context items and options. The document holds its
own copy of the sections, so it opens without the template it was made from. Context files are kept as paths, with the path
from the folder of the document in case both are moved, and read again when it opens; pasted text is in the document. A file is saved to a temporary file
first and then replaces the old one. A damaged file can be opened as text.

## Architecture

```
src/PromptStudio
  Core     the model: no MFC, no Windows controls, UTF-8 std::string
           PromptField, PromptTemplate      definitions, checks, JSON
           PromptDocument                   sections, values, conditions, context, options
           VariableResolver                 {{name}}
           ContextBuilder                   reads and cuts context, labels, duplicates
           SensitiveData, TokenEstimator
           PromptComposer                   document + context -> composed prompt
           PromptValidator                  the list of problems
  Export   MarkdownExporter, JsonExporter, PlainTextExporter: the composed prompt -> text
  Storage  PromptSerializer (.vprompt), TemplateRepository (built-in and own templates, favorites, recent)
  UI       the MFC part
           PromptStudioDoc, PromptStudioView   document and tab (CBaseDoc, CViewBase)
           PromptSectionPanel, DynamicFormPanel, PromptPreviewPanel, PromptControls
           TemplateBrowser, TemplateDesigner
           DocumentTextExtractor               PDF and Office text, through the engines of the viewers
tools/prompts     sources and compiler of the built-in templates
tests/promptstudio
```

```
 .vtemplate --> TemplateRepository --> PromptDocument <--> PromptSerializer <--> .vprompt
                                          |    ^
                       DynamicFormPanel --+    +-- TemplateBrowser
                                          v
 files --> ContextBuilder --> PromptComposer --> Markdown / JSON / text --> preview, copy, export
                                          +----> PromptValidator --> list of problems
```

* **One document model.** The three formats are written from the same composed prompt. The preview is the exact text that
  Copy and Export give.
* **Forms from data.** `CDynamicForm` makes the controls from the field definitions. The designer uses the same class for its
  own property page and for its preview.
* **Undo** keeps whole documents (the parts that did not change are shared) and joins typing in one field to one step.
* **Work outside the window thread.** Reading files and composing run on a worker with a copy of the document. An older
  result is dropped when the document has changed meanwhile.
* **VinaText's own parts are used** for tabs, the title and its `*`, recent files, the session, external changes, messages
  (`MessageCatalog.inc`), themes, icons, settings, the Scintilla control and the log. The log says what was done and how
  large it was, never what a prompt contains.

## Tests

| Test | Covers |
|---|---|
| `python tests/promptstudio/run.py` | Core, without the window: all 240 templates, the schema checks, every field type, conditions, variables, context, encodings, three formats, round trips, large input, sensitive data, damaged files |
| `python tests/promptstudio/run.py --asan --debug` | The same with AddressSanitizer |
| `python tests/promptstudio/app_test.py --all` | The Release program: library, forms, undo, context with Office files, export, several tabs, external changes, the designer, themes, the session, no network connection, privacy of the log, leaks |
| `python tests/promptstudio/monkey_test.py` | Random clicks, keys, commands, undo and closing: VinaText has to keep responding |
| `tests/release/UAT_checklist.md`, UAT-PROMPT | What only a person can judge |

These scripts are part of `tests/release/run_all.py`.

## Limits

* No AI model, no chat, no running of prompts, by design.
* A context file can have up to 20 MB (a setting, at most 200 MB). Larger ones are an error.
* Above a few MB the preview has no syntax colors.
* A folder field names the folder. The files in it are not read; add them as context.
* Pictures are not read as text.
* An unsaved prompt is not part of the session backup of text documents: VinaText asks to save it when it closes.
