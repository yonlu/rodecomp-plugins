// The talent trees and the character's talents, as the talent window sees them.
//
// The trees are this plugin's: the names, texts, icons, cells, maximum ranks and prerequisites of every talent, three
// trees per job line (TalentData.cpp). The server has the same trees by id (section 4 of its doc/talent_system.md)
// and decides everything else: which line the character is in, how many points it has earned and spent, and the rank
// it holds in each talent. TalentNet.h receives that and hands it over with SetState; nothing here changes a rank the
// character holds. Until the server has said so, when it says the job has no line, or when it names a line this
// plugin has no trees for, no tree is shown: then only GetState, HasTrees, Preview and NameOf mean anything, the
// other functions answer 0 or false, and GetTree and LineName must not be called.
//
// Ranks are planned first, as skill levels are in the skill window: a click plans one more rank, Apply sends the
// planned ranks to the server (PlannedEntries) and Reset drops them. The same rules as the server's decide what can
// be planned. Every state the server sends replaces the ranks and drops the planned ones.
//
// A preview shows the trees of any line whatever the character's job, with no rank, no point and nothing to plan,
// so that it is never taken for the character's talents (State::Preview).
#ifndef RODECOMP_PLUGINS_TALENTTREE_TALENTDATA_H
#define RODECOMP_PLUGINS_TALENTTREE_TALENTDATA_H

#include "Lang.h"

namespace talents {
  constexpr int kTreeCount = 3;
  constexpr int kColumns = 4;
  constexpr int kRows = 7;
  constexpr int kMaxTalents = 24;
  // A row opens when this many points per row above it are spent in its tree.
  constexpr int kPointsPerRow = 5;
  // Most talents a line has, so most entries of a state or of a plan.
  constexpr int kMaxEntries = kTreeCount * kMaxTalents;

  struct Talent {
    lang::Text name;
    // Texture of the talent's icon (data/texture/<icon>): 24x24, transparent where it is magenta.
    const char* icon;
    lang::Text description;
    int row;
    int column;
    int maxRank;
    // Index in the same tree of the talent that must be at its maximum rank first, or -1.
    int prerequisite;
  };

  // A tree's panel colours as red, green, blue, from its top to its bottom: the whole panel when the tree has no
  // background, its header and frame otherwise.
  struct Tint {
    int top[3];
    int bottom[3];
  };

  struct Tree {
    // The server's id of the tree. Its talents' ids follow from it: see IdOf in TalentData.cpp.
    int id;
    lang::Text name;
    // Texture of the tree's icon, as a talent's.
    const char* icon;
    // Texture drawn behind the tree (data/texture/<background>, 208x388), or nullptr for a plain panel.
    const char* background;
    Tint tint;
    const Talent* talents;
    int count;
  };

  // A talent by the server's id, and a rank.
  struct Entry {
    int id;
    int rank;
  };

  enum class State {
    // The server has sent no state (yet, or it has no talent system).
    Unknown,
    // The server says the character's job has no line.
    NoLine,
    // The server names a line this plugin has no trees for.
    UnknownLine,
    // The trees of the character's line, with its ranks and points.
    Trees,
    // The trees of a line chosen with Preview.
    Preview,
  };

  enum class Blocked {
    No,
    MaxRank,
    NoPoints,
    Row,
    Prerequisite,
    // The trees shown are a preview.
    Preview,
  };

  struct Update {
    // The trees shown, or the reason none is, changed.
    bool treesChanged;
    // Entries naming a talent this plugin does not have in the line; they are left out.
    int unknownTalents;
  };

  State GetState();
  // State::Trees or State::Preview.
  bool HasTrees();
  // The job line whose trees are shown.
  const lang::Text& LineName();
  const Tree& GetTree(int tree);
  // The name of a talent of any line, or nullptr for an id this plugin does not have.
  const lang::Text* NameOf(int id);

  // The server's state: the line (0 for none), the points earned and spent in it, and every talent with a rank.
  // Replaces everything known and drops the planned ranks.
  Update SetState(int lineId, int pointsEarned, int pointsSpent, const Entry* entries, int count);
  // A new connection to a map server: nothing is known until it sends a state. Returns whether that changed anything.
  bool Forget();

  // Shows the trees of the line called `key` ("knight", "priest") as a preview. False when `key` is none of these.
  bool Preview(const char* key);
  // Back to the character's own. Returns whether a preview was shown.
  bool EndPreview();

  // Points the character has earned, spent or not.
  int TotalPoints();
  // Points neither spent nor planned.
  int PointsLeft();
  int PlannedPoints();
  // Spent and planned points in a tree.
  int PointsIn(int tree);
  // The rank a talent has with its planned ranks, and the planned part alone.
  int Rank(int tree, int talent);
  int Planned(int tree, int talent);

  // Why one more rank cannot be planned now, or Blocked::No.
  Blocked LearnBlocked(int tree, int talent);

  // Each returns whether something changed. Neither does anything while an answer is awaited.
  bool Plan(int tree, int talent);
  bool DiscardPlan();
  // The planned talents, each once with the rank it is to end at: at most kMaxEntries. Returns how many.
  int PlannedEntries(Entry* entries);

  // Whether the planned ranks were sent and the server has not answered yet.
  bool Waiting();
  void SetWaiting(bool waiting);
}

#endif
