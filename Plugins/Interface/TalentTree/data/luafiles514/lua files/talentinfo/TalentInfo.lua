-- Projeto Yufa: the talent trees the talent window shows.
--
-- The game reads this file when it starts, and again whenever it is saved while the talent window is open (or on
-- the chat command followed by "reload"). A mistake leaves the trees as they were and is told in the chat window.
-- Texts are UTF-8 and in one language. A name is one text in quotes. A description (`desc`) is one text, or a list
-- of texts that are its lines: desc = { "The first line.", "", "The third, after an empty one." }. A line too
-- long for the window is broken between words.
--
-- The ids, rows, columns, maximum ranks and prerequisites are the server's too (db/talent_db.yml in the emulator,
-- listed in section 4 of its doc/talent_system.md): change both together, or the server refuses what the window
-- lets a player plan. Names, descriptions, icons, backgrounds and colours are this file's alone.
--
-- A tree is 4 columns (0 to 3) by 7 rows (0 to 6) and holds up to 24 talents, one per cell. `requires` names a
-- talent of the same tree, in the same column above or in the same row, with no talent between the two.
-- icon = "blade_00" is data\texture\talenttree\icons\blade_00.bmp (24x24, magenta is transparent);
-- background = "blade" is data\texture\talenttree\blade.bmp (208x388).
--
-- A description marks its keywords as {name:words}, and the window draws each kind in its colour:
--   {s:Golpe Fulminante}      a skill, by the name the game gives it: [Golpe Fulminante]
--   {v:+5 de ATQ}             a value gained
--   {p:-10% de DEF}           a penalty, or a cost that goes up
--   {c:com espadas de duas mãos}   a condition or a trigger
--   {n:(antes: +4)}           a note that matters less, as the value before
-- Mark the first mention of a keyword only, and keep a description to about three colours. A keyword cannot hold
-- another; a name that is not below is a mistake. Names and titles take no keywords.
--
-- A value that grows with the rank is a list between < and >, one value per rank: "{v:+<5/6/7> de ATQ}" in a talent
-- with maxRank = 3. The window shows the value of the rank the character holds (+6 de ATQ at rank 2; the first
-- value before the first rank) and all of them, +5/6/7 de ATQ, in a preview or a locked tab. The list must have as
-- many values as maxRank, or the file is refused. The values are text only: keep them as the server's.

-- The keywords' colours (RRGGBB, as the game's ^RRGGBB codes) and what is written around their words. These are
-- the colours the game's item descriptions give the same things. A new name here (letters and digits) is a new
-- keyword; the five below are built into the game, so one left out of this table keeps the values shown here.
TALENT_KEYWORDS = {
	s = { color = "FA4E09", open = "[", close = "]" },
	v = "0000FF",
	p = "FF0000",
	c = "008080",
	n = "777777",
}

TALENT_SETTINGS = {
	-- "pt" or "en": the language of the window's own texts (buttons, messages). This file's texts have one language.
	language = "pt",
	-- The chat command that opens the window. Followed by a line's key it previews that line's trees.
	command = "/talent",
	-- The window's default key in the key settings 
	key = "Alt+T",
}

TALENT_LINES = {
	-- Swordman
	[1] = {
		key = "swordman",
		name = "Espadachim",
		trees = {
			{
				id = 11,
				name = "Lâmina",
				icon = "tree_blade",
				background = "blade",
				tint = { top = { 104, 66, 30 }, bottom = { 34, 22, 14 } },
				talents = {
					[1101] = {
						name = "Maestria com Espada",
						icon = "blade_00",
						desc = {
							"A habilidade passiva {s:Perícia com Espada} passa a conceder {v:+<5/6/7> de ATQ} por nível.",
						},
						row = 0, column = 0, maxRank = 3,
					},
					[1102] = {
						name = "Maestria com Espada de Duas Mãos",
						icon = "blade_01",
						desc = {
							"A habilidade passiva {s:Perícia com Espada de Duas Mãos} passa a conceder {v:+<5/6/7> de ATQ} por nível.",
						},
						row = 0, column = 1, maxRank = 3,
					},
					[1103] = {
						name = "Golpe Fatal",
						icon = "blade_02",
						desc = "",
						row = 0, column = 2, maxRank = 3,
					},
					[1104] = {
						name = "Golpe Pesado",
						icon = "blade_03",
						desc = "",
						row = 1, column = 0, maxRank = 2,
					},
					[1105] = {
						name = "Força Explosiva",
						icon = "blade_04",
						desc = "",
						row = 1, column = 1, maxRank = 3,
					},
					[1114] = {
						name = "Foco de Batalha",
						icon = "blade_13",
						desc = "",
						row = 2, column = 2, maxRank = 5, requires = 1103,
					},
				},
			},
			{
				id = 12,
				name = "Frenesi",
				icon = "tree_frenzy",
				background = "frenzy",
				tint = { top = { 120, 34, 26 }, bottom = { 38, 12, 12 } },
				talents = {
					[1201] = {
						name = "Fúria Disciplinada",
						icon = "frenzy_00",
						desc = {
							"A habilidade {s:Golpe Fulminante} consome menos {v:<1/2/3/4/5> de SP}.",
						},
						row = 0, column = 1, maxRank = 5,
					},
					[1209] = {
						name = "Chama Contida",
						icon = "frenzy_08",
						desc = {
							"A habilidade {s:Impacto Explosivo} consome menos {v:<3/6/9/12/15> de SP}.",
						},
						row = 0, column = 2, maxRank = 5,
					},
					[1216] = {
						name = "Explosão",
						icon = "blade_04",
						desc = "A área da habilidade {s:Impacto Explosivo} aumenta para 7x7 células.",
						row = 1, column = 2, maxRank = 1, requires = 1209,
					},
				},
			},
			{
				id = 13,
				name = "Vigor",
				icon = "tree_guard",
				background = "guard",
				tint = { top = { 44, 76, 112 }, bottom = { 14, 24, 40 } },
				talents = {
					[1106] = {
						name = "Segundo Fôlego",
						icon = "blade_05",
						desc = "Exemplo: +10% de recuperação de HP parado por nível.",
						row = 2, column = 1, maxRank = 2, requires = 1204,
					},
					[1202] = {
						name = "Última Resistência",
						icon = "frenzy_01",
						desc = "Exemplo: Instinto de Sobrevivência ativa com 2% a mais de HP por nível.",
						row = 0, column = 1, maxRank = 5,
					},
					[1203] = {
						name = "Pele Grossa",
						icon = "frenzy_02",
						desc = "Exemplo: Vigor dura 2 segundos a mais por nível.",
						row = 0, column = 2, maxRank = 5,
					},
					[1204] = {
						name = "Recuperação em Marcha",
						icon = "frenzy_03",
						desc = "Exemplo: +10% de recuperação de HP andando por nível.",
						row = 1, column = 1, maxRank = 5,
					},
				},
			},
		},
	},
	-- Priest
	[2] = {
		key = "priest",
		name = "Sacerdote",
		trees = {
			{
				id = 21,
				name = "Graça",
				icon = "tree_grace",
				background = "grace",
				tint = { top = { 38, 110, 96 }, bottom = { 12, 36, 34 } },
				talents = {
					[2101] = {
						name = "Mãos que Curam",
						icon = "grace_00",
						desc = "Exemplo: Curar restaura 2% a mais de HP por nível.",
						row = 0, column = 0, maxRank = 5,
					},
					[2102] = {
						name = "Bênção Maior",
						icon = "grace_01",
						desc = "Exemplo: Bênção dura 10 segundos a mais por nível.",
						row = 0, column = 1, maxRank = 5,
					},
					[2103] = {
						name = "Pés Ligeiros",
						icon = "grace_02",
						desc = "Exemplo: Aumentar Agilidade custa 2 SP a menos por nível.",
						row = 0, column = 2, maxRank = 3,
					},
					[2104] = {
						name = "Remédio",
						icon = "grace_03",
						desc = "Exemplo: Medicar alcança 1 célula a mais por nível.",
						row = 1, column = 0, maxRank = 2,
					},
					[2105] = {
						name = "Fôlego Espiritual",
						icon = "grace_04",
						desc = "Exemplo: +10% de recuperação de SP parado por nível.",
						row = 1, column = 1, maxRank = 3,
					},
					[2106] = {
						name = "Água Benta",
						icon = "grace_05",
						desc = "Exemplo: Aqua Benedicta cria 1 garrafa a mais por nível.",
						row = 1, column = 3, maxRank = 2,
					},
					[2107] = {
						name = "Graça Purificadora",
						icon = "grace_06",
						desc = "Exemplo: Graça Divina também remove Sono.",
						row = 2, column = 0, maxRank = 1, requires = 2104,
					},
					[2108] = {
						name = "Coro",
						icon = "grace_07",
						desc = "Exemplo: Gloria dura 5 segundos a mais por nível.",
						row = 2, column = 1, maxRank = 3,
					},
					[2109] = {
						name = "Canto de Louvor",
						icon = "grace_08",
						desc = "Exemplo: Magnificat dura 10 segundos a mais por nível.",
						row = 2, column = 2, maxRank = 3,
					},
					[2110] = {
						name = "Solo Sagrado",
						icon = "grace_09",
						desc = "Exemplo: Santuário cura 1 alvo a mais por nível.",
						row = 3, column = 0, maxRank = 3,
					},
					[2111] = {
						name = "Maré de Mana",
						icon = "grace_10",
						desc = "Exemplo: suas habilidades custam 2% a menos de SP por nível.",
						row = 3, column = 2, maxRank = 2, requires = 2109,
					},
					[2112] = {
						name = "Retorno",
						icon = "grace_11",
						desc = "Exemplo: Ressuscitar conjura 15% mais rápido por nível.",
						row = 3, column = 3, maxRank = 2,
					},
					[2113] = {
						name = "Santuário Duradouro",
						icon = "grace_12",
						desc = "Exemplo: Santuário dura 2 segundos a mais por nível.",
						row = 4, column = 0, maxRank = 2, requires = 2110,
					},
					[2114] = {
						name = "Meditação",
						icon = "grace_13",
						desc = "Exemplo: +1% de cura realizada por nível.",
						row = 4, column = 1, maxRank = 5,
					},
					[2115] = {
						name = "Dádiva da Vida",
						icon = "grace_14",
						desc = "Exemplo: Ressuscitar devolve 20% a mais de HP.",
						row = 4, column = 3, maxRank = 1, requires = 2112,
					},
					[2116] = {
						name = "Cura em Grupo",
						icon = "grace_15",
						desc = "Exemplo: 5% de chance por nível de Curar também um aliado ao lado do alvo.",
						row = 5, column = 1, maxRank = 3,
					},
					[2117] = {
						name = "Sacramento",
						icon = "grace_16",
						desc = "Exemplo: B.S. Sacramenti não precisa mais de ajudantes.",
						row = 5, column = 2, maxRank = 1,
					},
					[2118] = {
						name = "Assunção",
						icon = "grace_17",
						desc = "Exemplo: Assumptio dura 20 segundos a mais.",
						row = 6, column = 1, maxRank = 1, requires = 2116,
					},
				},
			},
			{
				id = 22,
				name = "Exorcismo",
				icon = "tree_exorcism",
				background = "exorcism",
				tint = { top = { 92, 52, 128 }, bottom = { 28, 14, 44 } },
				talents = {
					[2201] = {
						name = "Perícia com Maça",
						icon = "exorcism_00",
						desc = "Exemplo: +2% de dano com maças por nível.",
						row = 0, column = 0, maxRank = 5,
					},
					[2202] = {
						name = "Caçador de Demônios",
						icon = "exorcism_01",
						desc = "Exemplo: +3 de dano contra mortos-vivos e demônios por nível.",
						row = 0, column = 1, maxRank = 5,
					},
					[2203] = {
						name = "Luz Cortante",
						icon = "exorcism_02",
						desc = "Exemplo: +10% de dano de Luz Divina por nível.",
						row = 0, column = 2, maxRank = 3,
					},
					[2204] = {
						name = "Unção",
						icon = "exorcism_03",
						desc = "Exemplo: Aspersio dura 30 segundos a mais por nível.",
						row = 1, column = 1, maxRank = 2,
					},
					[2205] = {
						name = "Luz Veloz",
						icon = "exorcism_04",
						desc = "Exemplo: Luz Divina conjura 25% mais rápido por nível.",
						row = 1, column = 2, maxRank = 2, requires = 2203,
					},
					[2206] = {
						name = "Peso da Culpa",
						icon = "exorcism_05",
						desc = "Exemplo: Diminuir Agilidade dura 5 segundos a mais por nível.",
						row = 1, column = 3, maxRank = 3,
					},
					[2207] = {
						name = "Mão Pesada",
						icon = "exorcism_06",
						desc = "Exemplo: Impositio Manus dá 2 a mais de ataque por nível.",
						row = 2, column = 0, maxRank = 3,
					},
					[2208] = {
						name = "Revelação Ardente",
						icon = "exorcism_07",
						desc = "Exemplo: Revelação causa 20% a mais de dano por nível.",
						row = 2, column = 1, maxRank = 2,
					},
					[2209] = {
						name = "Silêncio Sagrado",
						icon = "exorcism_08",
						desc = "Exemplo: Lex Divina dura 2 segundos a mais por nível.",
						row = 2, column = 3, maxRank = 3,
					},
					[2210] = {
						name = "Martelo da Fé",
						icon = "exorcism_09",
						desc = "Exemplo: +2% de chance de atordoar com maças por nível.",
						row = 3, column = 0, maxRank = 3,
					},
					[2211] = {
						name = "Esconjuro",
						icon = "exorcism_10",
						desc = "Exemplo: +2% de chance de sucesso de Esconjurar por nível.",
						row = 3, column = 2, maxRank = 3,
					},
					[2212] = {
						name = "Sentença",
						icon = "exorcism_11",
						desc = "Exemplo: Lex Aeterna custa metade do SP.",
						row = 3, column = 3, maxRank = 1, requires = 2209,
					},
					[2213] = {
						name = "Zelo",
						icon = "exorcism_12",
						desc = "Exemplo: +1% de dano sagrado por nível.",
						row = 4, column = 1, maxRank = 5,
					},
					[2214] = {
						name = "Cinzas",
						icon = "exorcism_13",
						desc = "Exemplo: Esconjurar causa 10% a mais de dano quando falha por nível.",
						row = 4, column = 2, maxRank = 2, requires = 2211,
					},
					[2215] = {
						name = "Círculo Maior",
						icon = "exorcism_14",
						desc = "Exemplo: Magnus Exorcismus dura 1 segundo a mais por nível.",
						row = 5, column = 1, maxRank = 2,
					},
					[2216] = {
						name = "Dupla Sentença",
						icon = "exorcism_15",
						desc = "Exemplo: 10% de chance por nível de Lex Aeterna não ser consumida.",
						row = 5, column = 3, maxRank = 2,
					},
					[2217] = {
						name = "Exorcismo Final",
						icon = "exorcism_16",
						desc = "Exemplo: Magnus Exorcismus atinge todas as raças.",
						row = 6, column = 1, maxRank = 1, requires = 2215,
					},
				},
			},
			{
				id = 23,
				name = "Égide",
				icon = "tree_aegis",
				background = "aegis",
				tint = { top = { 136, 108, 44 }, bottom = { 42, 32, 14 } },
				talents = {
					[2301] = {
						name = "Manto Divino",
						icon = "aegis_00",
						desc = "Exemplo: +1% de resistência a dano mágico por nível.",
						row = 0, column = 0, maxRank = 5,
					},
					[2302] = {
						name = "Coro dos Anjos",
						icon = "aegis_01",
						desc = "Exemplo: Angelus dá 2% a mais de defesa por nível.",
						row = 0, column = 1, maxRank = 5,
					},
					[2303] = {
						name = "Passo Seguro",
						icon = "aegis_02",
						desc = "Exemplo: Teleporte custa 2 SP a menos por nível.",
						row = 0, column = 3, maxRank = 2,
					},
					[2304] = {
						name = "Sopro Sagrado",
						icon = "aegis_03",
						desc = "Exemplo: Escudo Sagrado dura 2 segundos a mais por nível.",
						row = 1, column = 0, maxRank = 2,
					},
					[2305] = {
						name = "Coro Duradouro",
						icon = "aegis_04",
						desc = "Exemplo: Angelus dura 30 segundos a mais por nível.",
						row = 1, column = 1, maxRank = 3, requires = 2302,
					},
					[2306] = {
						name = "Portal Aberto",
						icon = "aegis_05",
						desc = "Exemplo: Portal fica aberto 5 segundos a mais por nível.",
						row = 1, column = 3, maxRank = 2, requires = 2303,
					},
					[2307] = {
						name = "Barreira",
						icon = "aegis_06",
						desc = "Exemplo: Kyrie Eleison bloqueia 1 golpe a mais por nível.",
						row = 2, column = 0, maxRank = 3,
					},
					[2308] = {
						name = "Antídoto",
						icon = "aegis_07",
						desc = "Exemplo: Retardar Veneno dura 10 segundos a mais por nível.",
						row = 2, column = 2, maxRank = 2,
					},
					[2309] = {
						name = "Sinal da Cruz",
						icon = "aegis_08",
						desc = "Exemplo: Signum Crusis reduz 2% a mais da defesa por nível.",
						row = 2, column = 3, maxRank = 3,
					},
					[2310] = {
						name = "Barreira Firme",
						icon = "aegis_09",
						desc = "Exemplo: Kyrie Eleison absorve 3% a mais do HP máximo por nível.",
						row = 3, column = 0, maxRank = 2, requires = 2307,
					},
					[2311] = {
						name = "Súplica",
						icon = "aegis_10",
						desc = "Exemplo: Suffragium dura 10 segundos a mais por nível.",
						row = 3, column = 1, maxRank = 3,
					},
					[2312] = {
						name = "Muralha",
						icon = "aegis_11",
						desc = "Exemplo: Escudo Mágico bloqueia 1 golpe a mais por nível.",
						row = 3, column = 2, maxRank = 3,
					},
					[2313] = {
						name = "Súplica Própria",
						icon = "aegis_12",
						desc = "Exemplo: Suffragium pode ser usado em você mesmo.",
						row = 4, column = 1, maxRank = 1, requires = 2311,
					},
					[2314] = {
						name = "Fé Inabalável",
						icon = "aegis_13",
						desc = "Exemplo: +2% de resistência a atordoamento por nível.",
						row = 4, column = 2, maxRank = 5,
					},
					[2315] = {
						name = "Mártir",
						icon = "aegis_14",
						desc = "Exemplo: Martírio custa 20% a menos de experiência por nível.",
						row = 4, column = 3, maxRank = 2,
					},
					[2316] = {
						name = "Solo Consagrado",
						icon = "aegis_15",
						desc = "Exemplo: Basílica dura 5 segundos a mais por nível.",
						row = 5, column = 1, maxRank = 2,
					},
					[2317] = {
						name = "Anjo da Guarda",
						icon = "aegis_16",
						desc = "Exemplo: 3% de chance por nível de sobreviver a um golpe fatal com 1 de HP.",
						row = 5, column = 3, maxRank = 3,
					},
					[2318] = {
						name = "Basílica Viva",
						icon = "aegis_17",
						desc = "Exemplo: você pode andar dentro da Basílica.",
						row = 6, column = 1, maxRank = 1, requires = 2316,
					},
				},
			},
		},
	},
	-- Knight
	[3] = {
		key = "knight",
		name = "Cavaleiro",
		trees = {
			{
				id = 31,
				name = "Espada",
				icon = "tree_blade",
				background = "blade",
				tint = { top = { 104, 66, 30 }, bottom = { 34, 22, 14 } },
				talents = {
					[1107] = {
						name = "Postura de Contra-Ataque",
						icon = "blade_06",
						desc = "Exemplo: Contra-Ataque dura 1 segundo a mais.",
						row = 1, column = 2, maxRank = 1,
					},
					[1108] = {
						name = "Lâmina Veloz",
						icon = "blade_07",
						desc = "Exemplo: +3% de velocidade de ataque com espadas de duas mãos por nível.",
						row = 0, column = 1, maxRank = 3,
					},
					[1111] = {
						name = "Lâmina de Aura",
						icon = "blade_10",
						desc = "Exemplo: Lâmina de Aura causa 10 de dano a mais por nível.",
						row = 1, column = 1, maxRank = 2, requires = 1108,
					},
					[1113] = {
						name = "Impacto de Tyr",
						icon = "blade_12",
						desc = "Exemplo: Impacto de Tyr acerta duas vezes um alvo sozinho.",
						row = 2, column = 1, maxRank = 1,
					},
					[1115] = {
						name = "Golpe Traumático",
						icon = "blade_14",
						desc = "Exemplo: o sangramento de Golpe Traumático dura 5 segundos a mais por nível.",
						row = 0, column = 0, maxRank = 2,
					},
					[1116] = {
						name = "Ataque Vital",
						icon = "blade_15",
						desc = "Exemplo: +5% de chance de quebra de Ataque Vital por nível.",
						row = 1, column = 0, maxRank = 3, requires = 1115,
					},
					[1212] = {
						name = "Aparar",
						icon = "frenzy_11",
						desc = "Exemplo: +2% de chance de aparar por nível.",
						row = 0, column = 2, maxRank = 2,
					},
				},
			},
			{
				id = 32,
				name = "Lança",
				icon = "tree_frenzy",
				background = "frenzy",
				tint = { top = { 120, 34, 26 }, bottom = { 38, 12, 12 } },
				talents = {
					[1109] = {
						name = "Estocada Perfurante",
						icon = "blade_08",
						desc = "Exemplo: Perfurar ignora 5% da defesa do alvo.",
						row = 1, column = 0, maxRank = 1,
					},
					[1110] = {
						name = "Brandir",
						icon = "blade_09",
						desc = "Exemplo: +5% de dano de Brandir Lança por nível.",
						row = 1, column = 1, maxRank = 3,
					},
					[1112] = {
						name = "Ferida Profunda",
						icon = "blade_11",
						desc = "Exemplo: Estocada empurra o alvo 1 célula a mais por nível.",
						row = 0, column = 2, maxRank = 2,
					},
					[1117] = {
						name = "Perfurar em Espiral",
						icon = "blade_16",
						desc = "Exemplo: Perfurar em Espiral pode ser usado sem lança.",
						row = 2, column = 1, maxRank = 1, requires = 1110,
					},
					[1207] = {
						name = "Perícia com Lança",
						icon = "frenzy_06",
						desc = "Exemplo: +2% de dano com lanças por nível.",
						row = 0, column = 1, maxRank = 3,
					},
					[1211] = {
						name = "Bumerangue",
						icon = "frenzy_10",
						desc = "Exemplo: Lança Bumerangue alcança 2 células a mais por nível.",
						row = 1, column = 2, maxRank = 2,
					},
				},
			},
			{
				id = 33,
				name = "Cavalaria",
				icon = "tree_guard",
				background = "guard",
				tint = { top = { 44, 76, 112 }, bottom = { 14, 24, 40 } },
				talents = {
					[1205] = {
						name = "Cavaleiro",
						icon = "frenzy_04",
						desc = "Exemplo: +5% de velocidade de movimento montado por nível.",
						row = 0, column = 0, maxRank = 3,
					},
					[1206] = {
						name = "Perícia em Montaria",
						icon = "frenzy_05",
						desc = "Exemplo: sem penalidade de velocidade de ataque montado.",
						row = 0, column = 1, maxRank = 1, requires = 1205,
					},
					[1208] = {
						name = "Investida",
						icon = "frenzy_07",
						desc = "Exemplo: Avanço Ofensivo conjura 10% mais rápido por nível.",
						row = 0, column = 2, maxRank = 5,
					},
					[1210] = {
						name = "Relaxar",
						icon = "frenzy_09",
						desc = "Exemplo: Relaxar continua ativo dentro de uma sala de chat.",
						row = 1, column = 1, maxRank = 1,
					},
					[1213] = {
						name = "Frenesi",
						icon = "frenzy_12",
						desc = "Exemplo: Frenesi não bloqueia mais a recuperação de HP por itens.",
						row = 2, column = 1, maxRank = 1, requires = 1210,
					},
					[1217] = {
						name = "Rugido do Dragão",
						icon = "frenzy_16",
						desc = "Exemplo: um rugido que amedronta os inimigos ao redor.",
						row = 2, column = 2, maxRank = 1, requires = 1213,
					},
				},
			},
		},
	},
	-- Crusader
	[4] = {
		key = "crusader",
		name = "Templário",
		trees = {
			{
				id = 41,
				name = "Escudo",
				icon = "tree_guard",
				background = "guard",
				tint = { top = { 44, 76, 112 }, bottom = { 14, 24, 40 } },
				talents = {
					[1302] = {
						name = "Bloqueio",
						icon = "guard_01",
						desc = "Exemplo: +1% de chance de bloquear com escudo por nível.",
						row = 0, column = 1, maxRank = 5,
					},
					[1304] = {
						name = "Punição Divina",
						icon = "guard_03",
						desc = "Exemplo: +4% de chance de atordoar com Punição Divina por nível.",
						row = 0, column = 2, maxRank = 5,
					},
					[1305] = {
						name = "Escudo Bumerangue",
						icon = "guard_04",
						desc = "Exemplo: Escudo Bumerangue alcança 1 célula a mais por nível.",
						row = 1, column = 2, maxRank = 3,
					},
					[1308] = {
						name = "Escudo Refletor",
						icon = "guard_07",
						desc = "Exemplo: Escudo Refletor devolve 3% a mais de dano por nível.",
						row = 1, column = 1, maxRank = 2, requires = 1302,
					},
					[1310] = {
						name = "Aura Sagrada",
						icon = "guard_09",
						desc = "Exemplo: Aura Sagrada reduz 5% menos a sua velocidade por nível.",
						row = 2, column = 1, maxRank = 3,
					},
					[1312] = {
						name = "Submissão",
						icon = "guard_11",
						desc = "Exemplo: um ataque bloqueado sempre empurra o agressor.",
						row = 1, column = 0, maxRank = 1,
					},
					[1317] = {
						name = "Choque Rápido",
						icon = "guard_16",
						desc = "Exemplo: +4% de dano de Choque Rápido por nível.",
						row = 3, column = 2, maxRank = 5,
					},
				},
			},
			{
				id = 42,
				name = "Sagrado",
				icon = "tree_aegis",
				background = "aegis",
				tint = { top = { 136, 108, 44 }, bottom = { 42, 32, 14 } },
				talents = {
					[1214] = {
						name = "Pressão",
						icon = "frenzy_13",
						desc = "Exemplo: Gloria Domini queima 5% a mais de SP por nível.",
						row = 2, column = 2, maxRank = 2,
					},
					[1301] = {
						name = "Fé",
						icon = "guard_00",
						desc = "Exemplo: +100 de HP máximo por nível.",
						row = 0, column = 0, maxRank = 2,
					},
					[1303] = {
						name = "Proteção Divina",
						icon = "guard_02",
						desc = "Exemplo: +2 de defesa contra mortos-vivos e demônios por nível.",
						row = 0, column = 1, maxRank = 5,
					},
					[1309] = {
						name = "Crux Divinum",
						icon = "guard_08",
						desc = "Exemplo: +3% de chance de cegar com Crux Divinum por nível.",
						row = 1, column = 1, maxRank = 3,
					},
					[1314] = {
						name = "Flagelo do Mal",
						icon = "guard_13",
						desc = "Exemplo: +3 de dano contra mortos-vivos e demônios por nível.",
						row = 1, column = 2, maxRank = 2,
					},
					[1315] = {
						name = "Crux Magnum",
						icon = "guard_14",
						desc = "Exemplo: Crux Magnum não fere mais você.",
						row = 2, column = 1, maxRank = 1, requires = 1309,
					},
					[1318] = {
						name = "Canto de Batalha",
						icon = "guard_17",
						desc = "Exemplo: Canto de Batalha não consome SP enquanto ativo.",
						row = 3, column = 1, maxRank = 1, requires = 1315,
					},
				},
			},
			{
				id = 43,
				name = "Devoção",
				icon = "tree_grace",
				background = "grace",
				tint = { top = { 38, 110, 96 }, bottom = { 12, 36, 34 } },
				talents = {
					[1215] = {
						name = "Preço de Sangue",
						icon = "frenzy_14",
						desc = "Exemplo: Sacrifício do Mártir custa 1% a menos de HP por nível.",
						row = 2, column = 2, maxRank = 2,
					},
					[1306] = {
						name = "Purificar",
						icon = "guard_05",
						desc = "Exemplo: Medicar remove mais um efeito negativo por nível.",
						row = 0, column = 1, maxRank = 3,
					},
					[1307] = {
						name = "Médico de Campo",
						icon = "guard_06",
						desc = "Exemplo: Curar restaura 10% a mais de HP em você mesmo.",
						row = 1, column = 1, maxRank = 1,
					},
					[1311] = {
						name = "Divina Providência",
						icon = "guard_10",
						desc = "Exemplo: +2% de resistência sagrada para o grupo por nível.",
						row = 0, column = 2, maxRank = 3,
					},
					[1313] = {
						name = "Redenção",
						icon = "guard_12",
						desc = "Exemplo: Redenção protege mais um aliado por nível.",
						row = 2, column = 1, maxRank = 2,
					},
					[1316] = {
						name = "Rapidez com Lança",
						icon = "guard_15",
						desc = "Exemplo: +2% de velocidade de ataque com lanças de duas mãos por nível.",
						row = 1, column = 2, maxRank = 3,
					},
				},
			},
		},
	},
}
