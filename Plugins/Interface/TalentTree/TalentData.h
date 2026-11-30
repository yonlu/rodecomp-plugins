// The talent trees and the character's talent points, as the talent window sees them.
//
// PLACEHOLDER: TalentData.cpp holds fixed sample trees and keeps the points in memory. It is the one place to replace
// when the server sends the trees and the character's points: the window only uses the functions below.
//
// Ranks are planned first, as skill levels are in the skill window: a click plans one more rank, Apply makes the
// planned ranks the character's, Reset drops them.
#ifndef RODECOMP_PLUGINS_TALENTTREE_TALENTDATA_H
#define RODECOMP_PLUGINS_TALENTTREE_TALENTDATA_H

#include "Lang.h"

namespace talents {
  constexpr int kTreeCount = 3;
  constexpr int kColumns = 4;
  constexpr int kRows = 7;
  // A row opens when this many points per row above it are spent in its tree.
  constexpr int kPointsPerRow = 5;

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

  struct Tree {
    lang::Text name;
    // Texture of the tree's icon, as a talent's.
    const char* icon;
    // Texture drawn behind the tree (data/texture/<background>, 208x388), or nullptr for a plain panel.
    const char* background;
    const Talent* talents;
    int count;
  };

  enum class Blocked {
    No,
    MaxRank,
    NoPoints,
    Row,
    Prerequisite,
  };

  const Tree& GetTree(int tree);

  // Points the character has earned, spent or not.
  int TotalPoints();
  // Points neither applied nor planned.
  int PointsLeft();
  int PlannedPoints();
  // Applied and planned points in a tree.
  int PointsIn(int tree);
  // Applied and planned ranks of a talent, and the planned part alone.
  int Rank(int tree, int talent);
  int Planned(int tree, int talent);

  // Why one more rank cannot be planned now, or Blocked::No.
  Blocked LearnBlocked(int tree, int talent);

  // Each returns whether something changed.
  bool Plan(int tree, int talent);
  bool DiscardPlan();
  // PLACEHOLDER: keeps the planned ranks in memory. This is where the request to the server goes.
  bool ApplyPlan();
  // PLACEHOLDER only, for trying the window: forgets every rank, applied or planned.
  bool ForgetAll();
}

#endif
