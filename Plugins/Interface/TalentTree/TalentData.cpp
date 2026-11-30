// PLACEHOLDER DATA. Sample trees with their own icons and backgrounds, and the points spent in them, kept in
// memory only: they survive closing the window and changing map, and are gone when the game exits. Replace this file
// (the tables and the bodies of the functions) with the trees and points the server sends.
#include "TalentData.h"

#include <cstddef>

// A text in Portuguese and in English.
#define L10N(portuguese, english) {{u8##portuguese, u8##english}}
// An icon of this sample: data/texture/talenttree/icons/<name>.bmp.
#define ICON(name) "talenttree\\icons\\" name ".bmp"

namespace talents {
  namespace {
    constexpr int kTotalPoints = 51;
    constexpr int kMaxTalents = 24;

    // name, icon, description, row, column, maximum rank, prerequisite. A prerequisite is in the same column above, or
    // in the same row beside, with no talent between the two: the window draws a straight arrow.
    constexpr Talent kBlade[] = {
      {L10N("Perícia com Espada", "Sword Mastery"), ICON("blade_00"),
       L10N("Exemplo: +2% de dano com espadas de uma mão por nível.", "Sample: +2% damage with one-handed swords per rank."), 0, 0, 3, -1},
      {L10N("Perícia com Duas Mãos", "Two-Handed Mastery"), ICON("blade_01"),
       L10N("Exemplo: +2% de dano com espadas de duas mãos por nível.", "Sample: +2% damage with two-handed swords per rank."), 0, 1, 5, -1},
      {L10N("Golpe Fatal", "Fatal Blow"), ICON("blade_02"),
       L10N("Exemplo: +3% de chance de atordoar com Golpe Fulminante por nível.", "Sample: +3% chance to stun with Bash per rank."), 0, 2, 3, -1},
      {L10N("Golpe Pesado", "Heavy Bash"), ICON("blade_03"),
       L10N("Exemplo: Golpe Fulminante custa 1 SP a menos por nível.", "Sample: Bash costs 1 SP less per rank."), 1, 0, 2, -1},
      {L10N("Força Explosiva", "Magnum Force"), ICON("blade_04"),
       L10N("Exemplo: Impacto Explosivo alcança 1 célula a mais por nível.", "Sample: Magnum Break reaches 1 cell further per rank."), 1, 1, 3, -1},
      {L10N("Segundo Fôlego", "Second Wind"), ICON("blade_05"),
       L10N("Exemplo: +10% de recuperação de HP parado por nível.", "Sample: +10% HP recovery while standing per rank."), 1, 3, 2, -1},
      {L10N("Postura de Contra-Ataque", "Counter Stance"), ICON("blade_06"),
       L10N("Exemplo: Contra-Ataque dura 1 segundo a mais.", "Sample: Auto Counter lasts 1 second longer."), 2, 1, 1, 4},
      {L10N("Lâmina Veloz", "Quickened Blade"), ICON("blade_07"),
       L10N("Exemplo: +3% de velocidade de ataque com espadas de duas mãos por nível.",
            "Sample: +3% attack speed with two-handed swords per rank."),
       2, 2, 3, 2},
      {L10N("Estocada Perfurante", "Piercing Thrust"), ICON("blade_08"),
       L10N("Exemplo: Perfurar ignora 5% da defesa do alvo.", "Sample: Pierce ignores 5% of the target's defence."), 3, 0, 1, -1},
      {L10N("Brandir", "Brandish"), ICON("blade_09"),
       L10N("Exemplo: +5% de dano de Brandir Lança por nível.", "Sample: +5% Brandish Spear damage per rank."), 3, 1, 3, -1},
      {L10N("Lâmina de Aura", "Aura Blade"), ICON("blade_10"),
       L10N("Exemplo: Lâmina de Aura causa 10 de dano a mais por nível.", "Sample: Aura Blade adds 10 more damage per rank."), 3, 2, 2, 7},
      {L10N("Ferida Profunda", "Deep Wound"), ICON("blade_11"),
       L10N("Exemplo: Estocada empurra o alvo 1 célula a mais por nível.", "Sample: Spear Stab pushes the target 1 cell further per rank."),
       4, 0, 2, -1},
      {L10N("Impacto de Tyr", "Bowling Bash"), ICON("blade_12"),
       L10N("Exemplo: Impacto de Tyr acerta duas vezes um alvo sozinho.", "Sample: Bowling Bash hits twice against a lone target."), 4, 1, 1, -1},
      {L10N("Foco de Batalha", "Battle Focus"), ICON("blade_13"),
       L10N("Exemplo: +1% de precisão por nível.", "Sample: +1% hit rate per rank."), 4, 2, 5, -1},
      {L10N("Golpe Traumático", "Head Crush"), ICON("blade_14"),
       L10N("Exemplo: o sangramento de Golpe Traumático dura 5 segundos a mais por nível.",
            "Sample: Head Crush bleeds for 5 seconds longer per rank."),
       5, 0, 2, -1},
      {L10N("Ataque Vital", "Joint Beat"), ICON("blade_15"),
       L10N("Exemplo: +5% de chance de quebra de Ataque Vital por nível.", "Sample: +5% Joint Beat break chance per rank."), 5, 2, 3, -1},
      {L10N("Perfurar em Espiral", "Spiral Pierce"), ICON("blade_16"),
       L10N("Exemplo: Perfurar em Espiral pode ser usado sem lança.", "Sample: Spiral Pierce can be used without a spear."), 6, 1, 1, 12},
    };

    constexpr Talent kFrenzy[] = {
      {L10N("Provocação", "Taunt"), ICON("frenzy_00"),
       L10N("Exemplo: Provocar reduz 1% a mais da defesa do alvo por nível.", "Sample: Provoke lowers the target's defence by 1% more per rank."),
       0, 1, 5, -1},
      {L10N("Última Resistência", "Last Stand"), ICON("frenzy_01"),
       L10N("Exemplo: Instinto de Sobrevivência ativa com 2% a mais de HP por nível.", "Sample: Auto Berserk starts at 2% more HP per rank."),
       0, 2, 5, -1},
      {L10N("Pele Grossa", "Thick Skin"), ICON("frenzy_02"),
       L10N("Exemplo: Vigor dura 2 segundos a mais por nível.", "Sample: Endure lasts 2 seconds longer per rank."), 1, 1, 5, -1},
      {L10N("Recuperação em Marcha", "Marching Recovery"), ICON("frenzy_03"),
       L10N("Exemplo: +10% de recuperação de HP andando por nível.", "Sample: +10% HP recovery while walking per rank."), 1, 2, 5, -1},
      {L10N("Cavaleiro", "Rider"), ICON("frenzy_04"),
       L10N("Exemplo: +5% de velocidade de movimento montado por nível.", "Sample: +5% movement speed while mounted per rank."), 2, 0, 3, -1},
      {L10N("Perícia em Montaria", "Cavalry Mastery"), ICON("frenzy_05"),
       L10N("Exemplo: sem penalidade de velocidade de ataque montado.", "Sample: no attack speed penalty while mounted."), 2, 1, 1, 4},
      {L10N("Perícia com Lança", "Spear Mastery"), ICON("frenzy_06"),
       L10N("Exemplo: +2% de dano com lanças por nível.", "Sample: +2% damage with spears per rank."), 2, 2, 3, -1},
      {L10N("Investida", "Charge"), ICON("frenzy_07"),
       L10N("Exemplo: Avanço Ofensivo conjura 10% mais rápido por nível.", "Sample: Charge Attack casts 10% faster per rank."), 2, 3, 5, -1},
      {L10N("Mão Ligeira", "Swift Hand"), ICON("frenzy_08"),
       L10N("Exemplo: +2% de velocidade de ataque com espadas de uma mão por nível.",
            "Sample: +2% attack speed with one-handed swords per rank."),
       3, 0, 5, -1},
      {L10N("Relaxar", "Relax"), ICON("frenzy_09"),
       L10N("Exemplo: Relaxar continua ativo dentro de uma sala de chat.", "Sample: Relax keeps working while sitting in a chat room."),
       3, 1, 1, -1},
      {L10N("Bumerangue", "Boomerang"), ICON("frenzy_10"),
       L10N("Exemplo: Lança Bumerangue alcança 2 células a mais por nível.", "Sample: Spear Boomerang reaches 2 cells further per rank."),
       3, 3, 2, -1},
      {L10N("Aparar", "Parry"), ICON("frenzy_11"),
       L10N("Exemplo: +2% de chance de aparar por nível.", "Sample: +2% chance to parry per rank."), 4, 0, 2, -1},
      {L10N("Frenesi", "Frenzy"), ICON("frenzy_12"),
       L10N("Exemplo: Frenesi não bloqueia mais a recuperação de HP por itens.", "Sample: Frenzy no longer blocks HP recovery from items."),
       4, 1, 1, 9},
      {L10N("Pressão", "Pressure"), ICON("frenzy_13"),
       L10N("Exemplo: Gloria Domini queima 5% a mais de SP por nível.", "Sample: Pressure burns 5% more SP per rank."), 4, 3, 2, -1},
      {L10N("Preço de Sangue", "Blood Price"), ICON("frenzy_14"),
       L10N("Exemplo: Sacrifício do Mártir custa 1% a menos de HP por nível.", "Sample: Sacrifice costs 1% less HP per rank."), 5, 0, 2, -1},
      {L10N("Sede de Sangue", "Blood Lust"), ICON("frenzy_15"),
       L10N("Exemplo: +2% de dano por 5 segundos após um abate por nível.", "Sample: +2% damage for 5 seconds after a kill per rank."),
       5, 2, 3, -1},
      {L10N("Rugido do Dragão", "Dragon Roar"), ICON("frenzy_16"),
       L10N("Exemplo: um rugido que amedronta os inimigos ao redor.", "Sample: a roar that frightens enemies around you."), 6, 1, 1, 12},
    };

    constexpr Talent kGuard[] = {
      {L10N("Fé", "Faith"), ICON("guard_00"), L10N("Exemplo: +100 de HP máximo por nível.", "Sample: +100 maximum HP per rank."), 0, 0, 2, -1},
      {L10N("Bloqueio", "Auto Guard"), ICON("guard_01"),
       L10N("Exemplo: +1% de chance de bloquear com escudo por nível.", "Sample: +1% chance to block with a shield per rank."), 0, 1, 5, -1},
      {L10N("Proteção Divina", "Divine Protection"), ICON("guard_02"),
       L10N("Exemplo: +2 de defesa contra mortos-vivos e demônios por nível.", "Sample: +2 defence against undead and demons per rank."),
       0, 2, 5, -1},
      {L10N("Punição Divina", "Shield Charge"), ICON("guard_03"),
       L10N("Exemplo: +4% de chance de atordoar com Punição Divina por nível.", "Sample: +4% Shield Charge stun chance per rank."), 1, 0, 5, -1},
      {L10N("Escudo Bumerangue", "Shield Boomerang"), ICON("guard_04"),
       L10N("Exemplo: Escudo Bumerangue alcança 1 célula a mais por nível.", "Sample: Shield Boomerang reaches 1 cell further per rank."),
       1, 2, 3, -1},
      {L10N("Purificar", "Cleanse"), ICON("guard_05"),
       L10N("Exemplo: Medicar remove mais um efeito negativo por nível.", "Sample: Cure also removes one more status per rank."), 1, 3, 3, -1},
      {L10N("Médico de Campo", "Field Medic"), ICON("guard_06"),
       L10N("Exemplo: Curar restaura 10% a mais de HP em você mesmo.", "Sample: Heal restores 10% more HP on yourself."), 2, 0, 1, -1},
      {L10N("Escudo Refletor", "Reflect Shield"), ICON("guard_07"),
       L10N("Exemplo: Escudo Refletor devolve 3% a mais de dano por nível.", "Sample: Reflect Shield returns 3% more damage per rank."),
       2, 1, 2, 1},
      {L10N("Crux Divinum", "Holy Cross"), ICON("guard_08"),
       L10N("Exemplo: +3% de chance de cegar com Crux Divinum por nível.", "Sample: +3% Holy Cross blind chance per rank."), 2, 2, 3, -1},
      {L10N("Aura Sagrada", "Defender"), ICON("guard_09"),
       L10N("Exemplo: Aura Sagrada reduz 5% menos a sua velocidade por nível.", "Sample: Defender slows you 5% less per rank."), 2, 3, 3, -1},
      {L10N("Divina Providência", "Providence"), ICON("guard_10"),
       L10N("Exemplo: +2% de resistência sagrada para o grupo por nível.", "Sample: +2% holy resistance for the party per rank."), 3, 0, 3, -1},
      {L10N("Submissão", "Shrink"), ICON("guard_11"),
       L10N("Exemplo: um ataque bloqueado sempre empurra o agressor.", "Sample: a blocked attack always pushes the attacker back."), 3, 1, 1, -1},
      {L10N("Redenção", "Devotion"), ICON("guard_12"),
       L10N("Exemplo: Redenção protege mais um aliado por nível.", "Sample: Devotion protects one more ally per rank."), 3, 2, 2, -1},
      {L10N("Flagelo do Mal", "Demon Bane"), ICON("guard_13"),
       L10N("Exemplo: +3 de dano contra mortos-vivos e demônios por nível.", "Sample: +3 damage against undead and demons per rank."),
       4, 0, 2, -1},
      {L10N("Crux Magnum", "Grand Cross"), ICON("guard_14"),
       L10N("Exemplo: Crux Magnum não fere mais você.", "Sample: Grand Cross no longer hurts you."), 4, 1, 1, 11},
      {L10N("Rapidez com Lança", "Spear Quicken"), ICON("guard_15"),
       L10N("Exemplo: +2% de velocidade de ataque com lanças de duas mãos por nível.",
            "Sample: +2% attack speed with two-handed spears per rank."),
       4, 2, 3, -1},
      {L10N("Choque Rápido", "Shield Chain"), ICON("guard_16"),
       L10N("Exemplo: +4% de dano de Choque Rápido por nível.", "Sample: +4% Shield Chain damage per rank."), 5, 2, 5, -1},
      {L10N("Canto de Batalha", "Gospel"), ICON("guard_17"),
       L10N("Exemplo: Canto de Batalha não consome SP enquanto ativo.", "Sample: Gospel costs no SP while it is active."), 6, 1, 1, 14},
    };

    template <std::size_t N>
    constexpr Tree MakeTree(lang::Text name, const char* icon, const char* background, const Talent (&list)[N]) {
      static_assert(N <= kMaxTalents);
      return {name, icon, background, list, static_cast<int>(N)};
    }

    constexpr Tree kTrees[kTreeCount] = {
      MakeTree(L10N("Lâmina", "Blade"), ICON("tree_blade"), "talenttree\\blade.bmp", kBlade),
      MakeTree(L10N("Frenesi", "Frenzy"), ICON("tree_frenzy"), "talenttree\\frenzy.bmp", kFrenzy),
      MakeTree(L10N("Guarda", "Guard"), ICON("tree_guard"), "talenttree\\guard.bmp", kGuard),
    };

    int g_applied[kTreeCount][kMaxTalents];
    int g_planned[kTreeCount][kMaxTalents];

    bool Valid(int tree, int talent) {
      return tree >= 0 && tree < kTreeCount && talent >= 0 && talent < kTrees[tree].count;
    }

    // Applied and planned points in the rows above `row`.
    int PointsAbove(int tree, int row) {
      int points = 0;
      for (int index = 0; index < kTrees[tree].count; ++index) {
        if (kTrees[tree].talents[index].row < row) {
          points += g_applied[tree][index] + g_planned[tree][index];
        }
      }
      return points;
    }
  }

  const Tree& GetTree(int tree) {
    return kTrees[tree];
  }

  int TotalPoints() {
    return kTotalPoints;
  }

  int PointsIn(int tree) {
    return PointsAbove(tree, kRows);
  }

  int PlannedPoints() {
    int points = 0;
    for (const auto& tree : g_planned) {
      for (const int planned : tree) {
        points += planned;
      }
    }
    return points;
  }

  int PointsLeft() {
    int spent = 0;
    for (int tree = 0; tree < kTreeCount; ++tree) {
      spent += PointsIn(tree);
    }
    return kTotalPoints - spent;
  }

  int Rank(int tree, int talent) {
    return Valid(tree, talent) ? g_applied[tree][talent] + g_planned[tree][talent] : 0;
  }

  int Planned(int tree, int talent) {
    return Valid(tree, talent) ? g_planned[tree][talent] : 0;
  }

  Blocked LearnBlocked(int tree, int talent) {
    const Talent& entry = kTrees[tree].talents[talent];
    if (Rank(tree, talent) >= entry.maxRank) {
      return Blocked::MaxRank;
    }
    if (PointsAbove(tree, entry.row) < entry.row * kPointsPerRow) {
      return Blocked::Row;
    }
    if (entry.prerequisite >= 0 && Rank(tree, entry.prerequisite) < kTrees[tree].talents[entry.prerequisite].maxRank) {
      return Blocked::Prerequisite;
    }
    if (PointsLeft() <= 0) {
      return Blocked::NoPoints;
    }
    return Blocked::No;
  }

  bool Plan(int tree, int talent) {
    if (!Valid(tree, talent) || LearnBlocked(tree, talent) != Blocked::No) {
      return false;
    }
    ++g_planned[tree][talent];
    return true;
  }

  bool DiscardPlan() {
    if (PlannedPoints() == 0) {
      return false;
    }
    for (auto& tree : g_planned) {
      for (int& planned : tree) {
        planned = 0;
      }
    }
    return true;
  }

  bool ApplyPlan() {
    if (PlannedPoints() == 0) {
      return false;
    }
    for (int tree = 0; tree < kTreeCount; ++tree) {
      for (int index = 0; index < kMaxTalents; ++index) {
        g_applied[tree][index] += g_planned[tree][index];
        g_planned[tree][index] = 0;
      }
    }
    return true;
  }

  bool ForgetAll() {
    if (PointsLeft() == kTotalPoints) {
      return false;
    }
    for (int tree = 0; tree < kTreeCount; ++tree) {
      for (int index = 0; index < kMaxTalents; ++index) {
        g_applied[tree][index] = 0;
        g_planned[tree][index] = 0;
      }
    }
    return true;
  }
}
