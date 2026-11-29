// Texts of the talent window in every language it knows.
//
// A text is written once per language as UTF-8 (u8"..."), so the sources read as they are spoken, and converted when
// first drawn to the code page the client draws text with (g_textCodePage: 1252 on a Brazilian client).
#ifndef RODECOMP_PLUGINS_TALENTTREE_LANG_H
#define RODECOMP_PLUGINS_TALENTTREE_LANG_H

namespace lang {
  enum Language {
    kPortuguese,
    kEnglish,
    kLanguageCount,
  };

  // One text, in the order of Language.
  struct Text {
    const char8_t* in[kLanguageCount];
  };

  void Select(Language language);

  // The text in the selected language, in the client's code page. The pointer stays valid.
  const char* Get(const Text& text);
}

#endif
