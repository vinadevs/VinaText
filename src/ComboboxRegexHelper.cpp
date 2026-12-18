/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "ComboboxRegexHelper.h"

void ComboboxRegexHelper::PopulateRegexFields(CComboBox& comboBox)
{
	comboBox.ResetContent();
	comboBox.AddString(Loc::T("search.match_any_character_one_time", L"Match any character one time"));
	comboBox.AddString(Loc::T("search.match_any_character_zero_or_more_times", L"Match any character zero or more times (wildcard *)"));
	comboBox.AddString(Loc::T("search.match_any_character_one_or_more_times", L"Match any character one or more times (wildcard ?)"));
	comboBox.AddString(Loc::T("search.match_any_single_character_in_the_set_abc", L"Match any single character in the set 'abc'"));
	comboBox.AddString(Loc::T("search.match_any_single_character_not_in_the_set_abc", L"Match any single character not in the set 'abc'"));
	comboBox.AddString(Loc::T("search.match_any_single_character_in_range_a_to_f", L"Match any single character in range a to f"));
	comboBox.AddString(Loc::T("search.match_any_word_character", L"Match any word character"));
	comboBox.AddString(Loc::T("search.match_any_decimal_digit", L"Match any decimal digit"));
	comboBox.AddString(Loc::T("search.match_any_whitespace_character", L"Match any whitespace character"));
	comboBox.AddString(Loc::T("search.match_any_character_zero_or_one_time", L"Match any character zero or one time"));
	comboBox.AddString(Loc::T("search.match_any_character_zero_or_more_times_2", L"Match any character zero or more times"));
	comboBox.AddString(Loc::T("search.match_any_character_one_or_more_times_2", L"Match any character one or more times"));
	comboBox.AddString(Loc::T("search.match_three_consecutive_decimal_digits", L"Match three consecutive decimal digits"));
	comboBox.AddString(Loc::T("search.match_at_beginning_or_end_of_word", L"Match at beginning or end of word"));
	comboBox.AddString(Loc::T("search.match_at_beginning_of_line", L"Match at beginning of line"));
	comboBox.AddString(Loc::T("search.match_a_line_break", L"Match a line break"));
	comboBox.AddString(Loc::T("search.match_at_end_of_line", L"Match at end of line"));
	comboBox.AddString(Loc::T("search.capture_and_impicitily_number_the", L"Capture and implicitly number the subexpression 'dog|cat'"));
	comboBox.AddString(Loc::T("search.backreference_the_first_captured", L"Backreference the first captured subexpression"));
	comboBox.AddString(Loc::T("search.capture_subexpression_dog_cat_and_name_it_pet", L"Capture subexpression 'dog|cat' and name it 'pet'"));
	comboBox.AddString(Loc::T("search.backreference_the_captured_subexpression", L"Backreference the captured subexpression named 'pet'"));
	comboBox.AddString(Loc::T("search.space_or_tab", L"Space or Tab"));
	comboBox.AddString(Loc::T("search.match_any_numeric_character", L"Match any numeric character"));
	comboBox.AddString(Loc::T("search.c_identifier", L"C/C++ identifier"));
	comboBox.AddString(Loc::T("search.quoted_string", L"Quoted string"));
	comboBox.AddString(Loc::T("search.match_a_hexadecimal_number", L"Match a hexadecimal number"));
	comboBox.AddString(Loc::T("search.match_integer_and_decimals", L"Match integer and decimals"));
	comboBox.SetCurSel(0);
}

void ComboboxRegexHelper::SetSearchFields(CComboBox& comboBox, CComboBox& comboBoxRegex)
{
	int iSel = comboBoxRegex.GetCurSel();
	if (iSel == 0)
	{
		comboBox.SetWindowTextW(_T("."));
	}
	else if (iSel == 1)
	{
		comboBox.SetWindowTextW(_T(".*"));
	}
	else if (iSel == 2)
	{
		comboBox.SetWindowTextW(_T(".+"));
	}
	else if (iSel == 3)
	{
		comboBox.SetWindowTextW(_T("[abc]"));
	}
	else if (iSel == 4)
	{
		comboBox.SetWindowTextW(_T("^[abc]"));
	}
	else if (iSel == 5)
	{
		comboBox.SetWindowTextW(_T("[a-f]"));
	}
	else if (iSel == 6)
	{
		comboBox.SetWindowTextW(_T("\\w"));
	}
	else if (iSel == 7)
	{
		comboBox.SetWindowTextW(_T("\\d"));
	}
	else if (iSel == 8)
	{
		comboBox.SetWindowTextW(_T("[^\\S\\r\\n]"));
	}
	else if (iSel == 9)
	{
		comboBox.SetWindowTextW(_T("be?"));
	}
	else if (iSel == 10)
	{
		comboBox.SetWindowTextW(_T("be*"));
	}
	else if (iSel == 11)
	{
		comboBox.SetWindowTextW(_T("be+"));
	}
	else if (iSel == 12)
	{
		comboBox.SetWindowTextW(_T("\\d{3}"));
	}
	else if (iSel == 13)
	{
		comboBox.SetWindowTextW(_T("\\b"));
	}
	else if (iSel == 14)
	{
		comboBox.SetWindowTextW(_T("^"));
	}
	else if (iSel == 15)
	{
		comboBox.SetWindowTextW(_T("\\r?\\n"));
	}
	else if (iSel == 16)
	{
		comboBox.SetWindowTextW(_T("(?=\r?$)"));
	}
	else if (iSel == 17)
	{
		comboBox.SetWindowTextW(_T("(dog|cat)"));
	}
	else if (iSel == 18)
	{
		comboBox.SetWindowTextW(_T("\\1"));
	}
	else if (iSel == 19)
	{
		comboBox.SetWindowTextW(_T("(?<pet>dog|cat)"));
	}
	else if (iSel == 20)
	{
		comboBox.SetWindowTextW(_T("\\k<pet>"));
	}
	else if (iSel == 21)
	{
		comboBox.SetWindowTextW(_T("[\\t]"));
	}
	else if (iSel == 22)
	{
		comboBox.SetWindowTextW(_T("\\d"));
	}
	else if (iSel == 23)
	{
		comboBox.SetWindowTextW(_T("\\b(_\\w+|[\\w-[0-9_]]\\w*)\\b"));
	}
	else if (iSel == 24)
	{
		comboBox.SetWindowTextW(_T("((\\\".+?\\\")|('.+?'))"));
	}
	else if (iSel == 25)
	{
		comboBox.SetWindowTextW(_T("\\b(_\\w+|[\\w-[0-9_]]\\w*)\\b"));
	}
	else if (iSel == 26)
	{
		comboBox.SetWindowTextW(_T("\\b[0-9]*\\.*[0-9]+\\b"));
	}
}
