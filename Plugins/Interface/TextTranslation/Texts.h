// The Korean texts the game has built in and draws on screen, with their translations.
#ifndef RODECOMP_PLUGINS_TEXTTRANSLATION_TEXTS_H
#define RODECOMP_PLUGINS_TEXTTRANSLATION_TEXTS_H

namespace texts {
  enum Language {
    kPortuguese,
    kEnglish,
    kLanguageCount,
  };

  struct BuiltIn {
    const char* korean;                  // as in rodecomp's source: code page 949 once compiled
    const char8_t* in[kLanguageCount];   // UTF-8, in the order of Language; %1 to %9 are a pattern's values
  };

  extern const BuiltIn kBuiltIn[];
  extern const int kBuiltInCount;
}

#endif
