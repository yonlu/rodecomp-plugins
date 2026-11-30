// The talent trees and the character's talent points, as the talent window sees them.
//
// PLACEHOLDER: TalentData.cpp holds fixed sample trees and keeps the points in memory. It is the one place to replace
// when the server sends the trees and the character's points: the window only uses the functions below.
//
// A job line (the Swordsman's, the Acolyte's) has its own three trees and its own points. The trees shown are those of
// the character's job; a job whose line has none yet shows no tree, and then only SetJob, HasTrees and ShowLine mean
// anything: the other functions answer 0 or false, and GetTree and LineName must not be called.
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

  // A tree's panel colours as red, green, blue, from its top to its bottom: the whole panel when the tree has no
  // background, its header and frame otherwise.
  struct Tint {
    int top[3];
    int bottom[3];
  };

  struct Tree {
    lang::Text name;
    // Texture of the tree's icon, as a talent's.
    const char* icon;
    // Texture drawn behind the tree (data/texture/<background>, 208x388), or nullptr for a plain panel.
    const char* background;
    Tint tint;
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

  // Tells the character's job (CSession::m_job). Returns whether the trees shown changed.
  bool SetJob(int job);
  bool HasTrees();
  // The job line whose trees are shown.
  const lang::Text& LineName();
  // PLACEHOLDER only, for trying the window: shows the trees of the line called `key` ("knight", "priest") whatever
  // the job, or the job's own again for "auto". False when `key` is none of these.
  bool ShowLine(const char* key);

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
  // PLACEHOLDER only, for trying the window: forgets every rank of the trees shown, applied or planned.
  bool ForgetAll();
}

#endif
