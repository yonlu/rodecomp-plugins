// The trees, three per job line (the Swordsman's and the Acolyte's so far), and the state the server sent for the
// character. The trees mirror the server's talent database (db/talent_db.yml, listed in section 4 of its
// doc/talent_system.md): same order, cells, maximum ranks and prerequisites. The texts are still samples of what a
// talent may do.
#include "TalentData.h"

#include <cstddef>
#include <cstring>

// A text in Portuguese and in English.
#define L10N(portuguese, english) {{u8##portuguese, u8##english}}
// An icon: data/texture/talenttree/icons/<name>.bmp.
#define ICON(name) "talenttree\\icons\\" name ".bmp"

namespace talents {
  namespace {
    // A talent's place in its array is part of its id (IdOf): a new talent goes at the end of its tree's array.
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

    constexpr Talent kGrace[] = {
      {L10N("Mãos que Curam", "Healing Hands"), ICON("grace_00"),
       L10N("Exemplo: Curar restaura 2% a mais de HP por nível.", "Sample: Heal restores 2% more HP per rank."), 0, 0, 5, -1},
      {L10N("Bênção Maior", "Greater Blessing"), ICON("grace_01"),
       L10N("Exemplo: Bênção dura 10 segundos a mais por nível.", "Sample: Blessing lasts 10 seconds longer per rank."), 0, 1, 5, -1},
      {L10N("Pés Ligeiros", "Fleet Feet"), ICON("grace_02"),
       L10N("Exemplo: Aumentar Agilidade custa 2 SP a menos por nível.", "Sample: Increase Agility costs 2 SP less per rank."), 0, 2, 3, -1},
      {L10N("Remédio", "Remedy"), ICON("grace_03"),
       L10N("Exemplo: Medicar alcança 1 célula a mais por nível.", "Sample: Cure reaches 1 cell further per rank."), 1, 0, 2, -1},
      {L10N("Fôlego Espiritual", "Spiritual Breath"), ICON("grace_04"),
       L10N("Exemplo: +10% de recuperação de SP parado por nível.", "Sample: +10% SP recovery while standing per rank."), 1, 1, 3, -1},
      {L10N("Água Benta", "Holy Water"), ICON("grace_05"),
       L10N("Exemplo: Aqua Benedicta cria 1 garrafa a mais por nível.", "Sample: Aqua Benedicta makes 1 more bottle per rank."), 1, 3, 2, -1},
      {L10N("Graça Purificadora", "Cleansing Grace"), ICON("grace_06"),
       L10N("Exemplo: Graça Divina também remove Sono.", "Sample: Status Recovery also removes Sleep."), 2, 0, 1, 3},
      {L10N("Coro", "Choir"), ICON("grace_07"),
       L10N("Exemplo: Gloria dura 5 segundos a mais por nível.", "Sample: Gloria lasts 5 seconds longer per rank."), 2, 1, 3, -1},
      {L10N("Canto de Louvor", "Song of Praise"), ICON("grace_08"),
       L10N("Exemplo: Magnificat dura 10 segundos a mais por nível.", "Sample: Magnificat lasts 10 seconds longer per rank."), 2, 2, 3, -1},
      {L10N("Solo Sagrado", "Hallowed Ground"), ICON("grace_09"),
       L10N("Exemplo: Santuário cura 1 alvo a mais por nível.", "Sample: Sanctuary heals 1 more target per rank."), 3, 0, 3, -1},
      {L10N("Maré de Mana", "Mana Tide"), ICON("grace_10"),
       L10N("Exemplo: suas habilidades custam 2% a menos de SP por nível.", "Sample: your skills cost 2% less SP per rank."), 3, 2, 2, 8},
      {L10N("Retorno", "Recall"), ICON("grace_11"),
       L10N("Exemplo: Ressuscitar conjura 15% mais rápido por nível.", "Sample: Resurrection casts 15% faster per rank."), 3, 3, 2, -1},
      {L10N("Santuário Duradouro", "Lasting Sanctuary"), ICON("grace_12"),
       L10N("Exemplo: Santuário dura 2 segundos a mais por nível.", "Sample: Sanctuary lasts 2 seconds longer per rank."), 4, 0, 2, 9},
      {L10N("Meditação", "Meditation"), ICON("grace_13"),
       L10N("Exemplo: +1% de cura realizada por nível.", "Sample: +1% healing done per rank."), 4, 1, 5, -1},
      {L10N("Dádiva da Vida", "Gift of Life"), ICON("grace_14"),
       L10N("Exemplo: Ressuscitar devolve 20% a mais de HP.", "Sample: Resurrection restores 20% more HP."), 4, 3, 1, 11},
      {L10N("Cura em Grupo", "Circle of Healing"), ICON("grace_15"),
       L10N("Exemplo: 5% de chance por nível de Curar também um aliado ao lado do alvo.",
            "Sample: 5% chance per rank for Heal to also heal an ally next to the target."),
       5, 1, 3, -1},
      {L10N("Sacramento", "Sacrament"), ICON("grace_16"),
       L10N("Exemplo: B.S. Sacramenti não precisa mais de ajudantes.", "Sample: B.S. Sacramenti no longer needs helpers."), 5, 2, 1, -1},
      {L10N("Assunção", "Ascension"), ICON("grace_17"),
       L10N("Exemplo: Assumptio dura 20 segundos a mais.", "Sample: Assumptio lasts 20 seconds longer."), 6, 1, 1, 15},
    };

    constexpr Talent kExorcism[] = {
      {L10N("Perícia com Maça", "Mace Mastery"), ICON("exorcism_00"),
       L10N("Exemplo: +2% de dano com maças por nível.", "Sample: +2% damage with maces per rank."), 0, 0, 5, -1},
      {L10N("Caçador de Demônios", "Demon Hunter"), ICON("exorcism_01"),
       L10N("Exemplo: +3 de dano contra mortos-vivos e demônios por nível.", "Sample: +3 damage against undead and demons per rank."),
       0, 1, 5, -1},
      {L10N("Luz Cortante", "Searing Light"), ICON("exorcism_02"),
       L10N("Exemplo: +10% de dano de Luz Divina por nível.", "Sample: +10% Holy Light damage per rank."), 0, 2, 3, -1},
      {L10N("Unção", "Anointing"), ICON("exorcism_03"),
       L10N("Exemplo: Aspersio dura 30 segundos a mais por nível.", "Sample: Aspersio lasts 30 seconds longer per rank."), 1, 1, 2, -1},
      {L10N("Luz Veloz", "Swift Light"), ICON("exorcism_04"),
       L10N("Exemplo: Luz Divina conjura 25% mais rápido por nível.", "Sample: Holy Light casts 25% faster per rank."), 1, 2, 2, 2},
      {L10N("Peso da Culpa", "Weight of Guilt"), ICON("exorcism_05"),
       L10N("Exemplo: Diminuir Agilidade dura 5 segundos a mais por nível.", "Sample: Decrease Agility lasts 5 seconds longer per rank."),
       1, 3, 3, -1},
      {L10N("Mão Pesada", "Heavy Hand"), ICON("exorcism_06"),
       L10N("Exemplo: Impositio Manus dá 2 a mais de ataque por nível.", "Sample: Impositio Manus gives 2 more attack per rank."),
       2, 0, 3, -1},
      {L10N("Revelação Ardente", "Burning Revelation"), ICON("exorcism_07"),
       L10N("Exemplo: Revelação causa 20% a mais de dano por nível.", "Sample: Ruwach deals 20% more damage per rank."), 2, 1, 2, -1},
      {L10N("Silêncio Sagrado", "Holy Silence"), ICON("exorcism_08"),
       L10N("Exemplo: Lex Divina dura 2 segundos a mais por nível.", "Sample: Lex Divina lasts 2 seconds longer per rank."), 2, 3, 3, -1},
      {L10N("Martelo da Fé", "Hammer of Faith"), ICON("exorcism_09"),
       L10N("Exemplo: +2% de chance de atordoar com maças por nível.", "Sample: +2% chance to stun with maces per rank."), 3, 0, 3, -1},
      {L10N("Esconjuro", "Banishment"), ICON("exorcism_10"),
       L10N("Exemplo: +2% de chance de sucesso de Esconjurar por nível.", "Sample: +2% Turn Undead success chance per rank."), 3, 2, 3, -1},
      {L10N("Sentença", "Sentence"), ICON("exorcism_11"),
       L10N("Exemplo: Lex Aeterna custa metade do SP.", "Sample: Lex Aeterna costs half the SP."), 3, 3, 1, 8},
      {L10N("Zelo", "Zeal"), ICON("exorcism_12"), L10N("Exemplo: +1% de dano sagrado por nível.", "Sample: +1% holy damage per rank."), 4, 1, 5, -1},
      {L10N("Cinzas", "Ashes"), ICON("exorcism_13"),
       L10N("Exemplo: Esconjurar causa 10% a mais de dano quando falha por nível.",
            "Sample: Turn Undead deals 10% more damage when it fails per rank."),
       4, 2, 2, 10},
      {L10N("Círculo Maior", "Greater Circle"), ICON("exorcism_14"),
       L10N("Exemplo: Magnus Exorcismus dura 1 segundo a mais por nível.", "Sample: Magnus Exorcismus lasts 1 second longer per rank."),
       5, 1, 2, -1},
      {L10N("Dupla Sentença", "Double Sentence"), ICON("exorcism_15"),
       L10N("Exemplo: 10% de chance por nível de Lex Aeterna não ser consumida.",
            "Sample: 10% chance per rank that Lex Aeterna is not used up."),
       5, 3, 2, -1},
      {L10N("Exorcismo Final", "Final Exorcism"), ICON("exorcism_16"),
       L10N("Exemplo: Magnus Exorcismus atinge todas as raças.", "Sample: Magnus Exorcismus hits every race."), 6, 1, 1, 14},
    };

    constexpr Talent kAegis[] = {
      {L10N("Manto Divino", "Divine Mantle"), ICON("aegis_00"),
       L10N("Exemplo: +1% de resistência a dano mágico por nível.", "Sample: +1% resistance to magic damage per rank."), 0, 0, 5, -1},
      {L10N("Coro dos Anjos", "Angel Choir"), ICON("aegis_01"),
       L10N("Exemplo: Angelus dá 2% a mais de defesa por nível.", "Sample: Angelus gives 2% more defence per rank."), 0, 1, 5, -1},
      {L10N("Passo Seguro", "Safe Passage"), ICON("aegis_02"),
       L10N("Exemplo: Teleporte custa 2 SP a menos por nível.", "Sample: Teleport costs 2 SP less per rank."), 0, 3, 2, -1},
      {L10N("Sopro Sagrado", "Holy Breath"), ICON("aegis_03"),
       L10N("Exemplo: Escudo Sagrado dura 2 segundos a mais por nível.", "Sample: Pneuma lasts 2 seconds longer per rank."), 1, 0, 2, -1},
      {L10N("Coro Duradouro", "Lasting Choir"), ICON("aegis_04"),
       L10N("Exemplo: Angelus dura 30 segundos a mais por nível.", "Sample: Angelus lasts 30 seconds longer per rank."), 1, 1, 3, 1},
      {L10N("Portal Aberto", "Open Gate"), ICON("aegis_05"),
       L10N("Exemplo: Portal fica aberto 5 segundos a mais por nível.", "Sample: Warp Portal stays open 5 seconds longer per rank."),
       1, 3, 2, 2},
      {L10N("Barreira", "Barrier"), ICON("aegis_06"),
       L10N("Exemplo: Kyrie Eleison bloqueia 1 golpe a mais por nível.", "Sample: Kyrie Eleison blocks 1 more hit per rank."), 2, 0, 3, -1},
      {L10N("Antídoto", "Antidote"), ICON("aegis_07"),
       L10N("Exemplo: Retardar Veneno dura 10 segundos a mais por nível.", "Sample: Slow Poison lasts 10 seconds longer per rank."),
       2, 2, 2, -1},
      {L10N("Sinal da Cruz", "Sign of the Cross"), ICON("aegis_08"),
       L10N("Exemplo: Signum Crusis reduz 2% a mais da defesa por nível.", "Sample: Signum Crucis lowers defence by 2% more per rank."),
       2, 3, 3, -1},
      {L10N("Barreira Firme", "Firm Barrier"), ICON("aegis_09"),
       L10N("Exemplo: Kyrie Eleison absorve 3% a mais do HP máximo por nível.",
            "Sample: Kyrie Eleison absorbs 3% more of maximum HP per rank."),
       3, 0, 2, 6},
      {L10N("Súplica", "Supplication"), ICON("aegis_10"),
       L10N("Exemplo: Suffragium dura 10 segundos a mais por nível.", "Sample: Suffragium lasts 10 seconds longer per rank."), 3, 1, 3, -1},
      {L10N("Muralha", "Rampart"), ICON("aegis_11"),
       L10N("Exemplo: Escudo Mágico bloqueia 1 golpe a mais por nível.", "Sample: Safety Wall blocks 1 more hit per rank."), 3, 2, 3, -1},
      {L10N("Súplica Própria", "Self Supplication"), ICON("aegis_12"),
       L10N("Exemplo: Suffragium pode ser usado em você mesmo.", "Sample: Suffragium can be used on yourself."), 4, 1, 1, 10},
      {L10N("Fé Inabalável", "Unshaken Faith"), ICON("aegis_13"),
       L10N("Exemplo: +2% de resistência a atordoamento por nível.", "Sample: +2% resistance to stun per rank."), 4, 2, 5, -1},
      {L10N("Mártir", "Martyr"), ICON("aegis_14"),
       L10N("Exemplo: Martírio custa 20% a menos de experiência por nível.", "Sample: Redemptio costs 20% less experience per rank."),
       4, 3, 2, -1},
      {L10N("Solo Consagrado", "Consecrated Ground"), ICON("aegis_15"),
       L10N("Exemplo: Basílica dura 5 segundos a mais por nível.", "Sample: Basilica lasts 5 seconds longer per rank."), 5, 1, 2, -1},
      {L10N("Anjo da Guarda", "Guardian Angel"), ICON("aegis_16"),
       L10N("Exemplo: 3% de chance por nível de sobreviver a um golpe fatal com 1 de HP.",
            "Sample: 3% chance per rank to survive a fatal hit with 1 HP."),
       5, 3, 3, -1},
      {L10N("Basílica Viva", "Living Basilica"), ICON("aegis_17"),
       L10N("Exemplo: você pode andar dentro da Basílica.", "Sample: you can walk inside Basilica."), 6, 1, 1, 15},
    };

    template <std::size_t N>
    constexpr Tree MakeTree(int id, lang::Text name, const char* icon, const char* background, Tint tint, const Talent (&list)[N]) {
      static_assert(N <= kMaxTalents);
      return {id, name, icon, background, tint, list, static_cast<int>(N)};
    }

    // The trees of a job line. `id` is the server's id of the line, `key` its name for Preview.
    struct Line {
      int id;
      const char* key;
      lang::Text name;
      Tree trees[kTreeCount];
    };

    constexpr Line kLines[] = {
      {1,
       "knight",
       L10N("Cavaleiro", "Knight"),
       {
         MakeTree(11, L10N("Lâmina", "Blade"), ICON("tree_blade"), "talenttree\\blade.bmp", {{104, 66, 30}, {34, 22, 14}}, kBlade),
         MakeTree(12, L10N("Frenesi", "Frenzy"), ICON("tree_frenzy"), "talenttree\\frenzy.bmp", {{120, 34, 26}, {38, 12, 12}}, kFrenzy),
         MakeTree(13, L10N("Guarda", "Guard"), ICON("tree_guard"), "talenttree\\guard.bmp", {{44, 76, 112}, {14, 24, 40}}, kGuard),
       }},
      {2,
       "priest",
       L10N("Sacerdote", "Priest"),
       {
         MakeTree(21, L10N("Graça", "Grace"), ICON("tree_grace"), "talenttree\\grace.bmp", {{38, 110, 96}, {12, 36, 34}}, kGrace),
         MakeTree(22, L10N("Exorcismo", "Exorcism"), ICON("tree_exorcism"), "talenttree\\exorcism.bmp", {{92, 52, 128}, {28, 14, 44}},
                  kExorcism),
         MakeTree(23, L10N("Égide", "Aegis"), ICON("tree_aegis"), "talenttree\\aegis.bmp", {{136, 108, 44}, {42, 32, 14}}, kAegis),
       }},
    };
    constexpr int kLineCount = static_cast<int>(sizeof(kLines) / sizeof(kLines[0]));
    constexpr int kNoLine = -1;

    // What the server said last: State::Unknown, NoLine, UnknownLine or Trees, and for Trees the line, its points and
    // the rank of each of its talents.
    State g_state = State::Unknown;
    int g_line = kNoLine;
    int g_earned;
    int g_spent;
    int g_applied[kTreeCount][kMaxTalents];
    int g_planned[kTreeCount][kMaxTalents];
    bool g_waiting;
    // The line shown as a preview instead, or kNoLine.
    int g_preview = kNoLine;

    // The server's id of a talent: its tree's id, then its place in the tree's array from 1 (1101 is the first talent
    // of tree 11). The server's database gives every talent the id this makes.
    constexpr int IdOf(const Tree& tree, int index) {
      return tree.id * 100 + index + 1;
    }

    int Shown() {
      return g_preview != kNoLine ? g_preview : g_line;
    }

    bool Valid(int tree, int talent) {
      return Shown() != kNoLine && tree >= 0 && tree < kTreeCount && talent >= 0 && talent < kLines[Shown()].trees[tree].count;
    }

    // Spent and planned points of the character's line in the rows above `row`.
    int PointsAbove(int tree, int row) {
      int points = 0;
      for (int index = 0; index < kLines[g_line].trees[tree].count; ++index) {
        if (kLines[g_line].trees[tree].talents[index].row < row) {
          points += g_applied[tree][index] + g_planned[tree][index];
        }
      }
      return points;
    }

    void ClearState() {
      g_line = kNoLine;
      g_earned = 0;
      g_spent = 0;
      std::memset(g_applied, 0, sizeof(g_applied));
      std::memset(g_planned, 0, sizeof(g_planned));
    }
  }

  State GetState() {
    return g_preview != kNoLine ? State::Preview : g_state;
  }

  bool HasTrees() {
    return Shown() != kNoLine;
  }

  const lang::Text& LineName() {
    return kLines[Shown()].name;
  }

  const Tree& GetTree(int tree) {
    return kLines[Shown()].trees[tree];
  }

  const lang::Text* NameOf(int id) {
    for (const Line& line : kLines) {
      for (const Tree& tree : line.trees) {
        for (int index = 0; index < tree.count; ++index) {
          if (IdOf(tree, index) == id) {
            return &tree.talents[index].name;
          }
        }
      }
    }
    return nullptr;
  }

  Update SetState(int lineId, int pointsEarned, int pointsSpent, const Entry* entries, int count) {
    const State stateBefore = g_state;
    const int lineBefore = g_line;
    Update update = {false, 0};
    ClearState();
    g_state = lineId == 0 ? State::NoLine : State::UnknownLine;
    for (int line = 0; line < kLineCount && lineId != 0; ++line) {
      if (kLines[line].id == lineId) {
        g_state = State::Trees;
        g_line = line;
      }
    }
    if (g_state == State::Trees) {
      g_earned = pointsEarned;
      g_spent = pointsSpent;
      for (int entry = 0; entry < count; ++entry) {
        bool known = false;
        for (int tree = 0; tree < kTreeCount && !known; ++tree) {
          const Tree& list = kLines[g_line].trees[tree];
          for (int index = 0; index < list.count && !known; ++index) {
            if (IdOf(list, index) == entries[entry].id) {
              g_applied[tree][index] = entries[entry].rank;
              known = true;
            }
          }
        }
        if (!known) {
          ++update.unknownTalents;
        }
      }
    }
    update.treesChanged = g_preview == kNoLine && (g_state != stateBefore || g_line != lineBefore);
    return update;
  }

  bool Forget() {
    const bool changed = g_state != State::Unknown || g_waiting;
    ClearState();
    g_state = State::Unknown;
    g_waiting = false;
    return changed;
  }

  bool Preview(const char* key) {
    for (int line = 0; line < kLineCount; ++line) {
      if (_stricmp(key, kLines[line].key) == 0) {
        g_preview = line;
        return true;
      }
    }
    return false;
  }

  bool EndPreview() {
    const bool shown = g_preview != kNoLine;
    g_preview = kNoLine;
    return shown;
  }

  int TotalPoints() {
    return GetState() == State::Trees ? g_earned : 0;
  }

  int PointsIn(int tree) {
    return GetState() == State::Trees ? PointsAbove(tree, kRows) : 0;
  }

  int PlannedPoints() {
    int points = 0;
    if (GetState() == State::Trees) {
      for (const auto& tree : g_planned) {
        for (const int planned : tree) {
          points += planned;
        }
      }
    }
    return points;
  }

  // The server's count of the points spent, not the ranks added up here: it also covers a talent this plugin does
  // not have.
  int PointsLeft() {
    return GetState() == State::Trees ? g_earned - g_spent - PlannedPoints() : 0;
  }

  int Rank(int tree, int talent) {
    return GetState() == State::Trees && Valid(tree, talent) ? g_applied[tree][talent] + g_planned[tree][talent] : 0;
  }

  int Planned(int tree, int talent) {
    return GetState() == State::Trees && Valid(tree, talent) ? g_planned[tree][talent] : 0;
  }

  // The server's rules (section 2.2 of its document), in its order.
  Blocked LearnBlocked(int tree, int talent) {
    if (GetState() != State::Trees) {
      return Blocked::Preview;
    }
    const Tree& list = GetTree(tree);
    const Talent& entry = list.talents[talent];
    if (Rank(tree, talent) >= entry.maxRank) {
      return Blocked::MaxRank;
    }
    if (PointsAbove(tree, entry.row) < entry.row * kPointsPerRow) {
      return Blocked::Row;
    }
    if (entry.prerequisite >= 0 && Rank(tree, entry.prerequisite) < list.talents[entry.prerequisite].maxRank) {
      return Blocked::Prerequisite;
    }
    if (PointsLeft() <= 0) {
      return Blocked::NoPoints;
    }
    return Blocked::No;
  }

  bool Plan(int tree, int talent) {
    if (g_waiting || !Valid(tree, talent) || LearnBlocked(tree, talent) != Blocked::No) {
      return false;
    }
    ++g_planned[tree][talent];
    return true;
  }

  bool DiscardPlan() {
    if (g_waiting || PlannedPoints() == 0) {
      return false;
    }
    std::memset(g_planned, 0, sizeof(g_planned));
    return true;
  }

  int PlannedEntries(Entry* entries) {
    int count = 0;
    if (GetState() == State::Trees) {
      for (int tree = 0; tree < kTreeCount; ++tree) {
        const Tree& list = kLines[g_line].trees[tree];
        for (int index = 0; index < list.count; ++index) {
          if (g_planned[tree][index] > 0) {
            entries[count++] = {IdOf(list, index), g_applied[tree][index] + g_planned[tree][index]};
          }
        }
      }
    }
    return count;
  }

  bool Waiting() {
    return g_waiting;
  }

  void SetWaiting(bool waiting) {
    g_waiting = waiting;
  }
}
