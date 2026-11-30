// The table of translations: Korean text, as the game holds it (code page 949), to the text shown instead.
//
// A key with printf conversions (%d, %s) is a pattern: it matches what the game's sprintf made of it ("%d개" matches
// "12개"), and its translation names the values by position, %1 to %9, so a language may reorder them. A %d value must
// be a number; a %s value that is itself a key of the table is translated too ("만복도 : %s" with "배고픔").
#ifndef RODECOMP_PLUGINS_TEXTTRANSLATION_TRANSLATE_H
#define RODECOMP_PLUGINS_TEXTTRANSLATION_TRANSLATE_H

#include <string>
#include <string_view>

namespace translate {
  enum class Kind {
    None,    // not in the table: draw as the game does
    Text,    // draw the translation
    Korean,  // in the table without a translation: draw the Korean text itself, decoded as Korean
  };

  // `text` from one Windows code page to another (CP_UTF8, 949, 1252...).
  std::string Convert(std::string_view text, unsigned from, unsigned to);

  // Adds a text, or replaces the translation of one added before. `korean` is in code page 949, `translation` in
  // UTF-8; an empty translation shows the Korean text itself. False for a pattern that cannot be matched: two values
  // with nothing between them. Only before the first Find.
  bool Add(std::string_view korean, std::string_view translation);

  // What to draw for `text` on a context that decodes with `codePage`. For Kind::Text, `translation` is the text in
  // that code page, valid until this thread's next Find.
  Kind Find(std::string_view text, unsigned codePage, std::string_view& translation);
}

#endif
