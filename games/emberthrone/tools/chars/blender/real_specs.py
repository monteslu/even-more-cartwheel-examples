# Ember Throne's realistic cast for real_cast.py. Each figure: a MakeHuman body (macro: MakeHuman's sliders, 0..1:
# gender 0 female .. 1 male, age 0.5 is 25 years, muscle, weight, proportions 1 the idealised), sized so its head joint
# stands at head_y (metres, before the kind's scale; the old figures' heights, so the cameras, the hit boxes and the
# hair springs stay where they were), skin (a MakeHuman skin), eyes (iris: the colour, sRGB), brows, lashes, hair (a
# MakeHuman hair, coloured; hair_chains: its parts on bone chains for the springs, build_chars.py swing_chains), the
# MakeHuman clothes (asset, mat: a material below, detail: how much of the garment's own painted folds and seams stay)
# and the generated pieces (real_gear.py: kind, mat and the piece's shape). Silhouette and colour per figure as before:
# the wayfarer copper-haired in teal and amber, the warden in crimson and steel, the King in red and gold.
#   tex: the skin's size (the gear and the hair atlases follow it unless given); arm_out: degrees the arms hang out
GREEN_EYE = (0.2, 0.45, 0.3)

# the materials: an ambientCG set (real_tex.py LIB) dyed (tint, sRGB; keep: how much of the set's own colour stays)
MATS = {
    'tunic_teal': dict(lib='wool', tint=(0.06, 0.40, 0.38), keep=0.1),
    'leggings_plum': dict(lib='wool', tint=(0.17, 0.10, 0.19), keep=0.1),
    'boot_brown': dict(lib='leather_old', tint=(0.27, 0.15, 0.08), keep=0.5),
    'leather_amber': dict(lib='leather_old', tint=(0.58, 0.34, 0.14), keep=0.5),
    'leather_dark': dict(lib='leather', tint=(0.17, 0.10, 0.06), keep=0.35),
    'glove_brown': dict(lib='leather', tint=(0.22, 0.12, 0.07), keep=0.3),
    'steel': dict(lib='steel'),
    'steel_dark': dict(lib='steel', grade=0.7),
    'iron': dict(lib='iron'),
    'gold': dict(lib='gold'),
    'bronze': dict(lib='bronze'),
    'gem_red': dict(lib='gem', tint=(0.55, 0.02, 0.02)),
    'crimson_wool': dict(lib='wool', tint=(0.46, 0.05, 0.06), keep=0.1),
    'navy_wool': dict(lib='wool', tint=(0.11, 0.13, 0.22), keep=0.1),
    'boot_dark': dict(lib='leather_old', tint=(0.16, 0.10, 0.06), keep=0.5),
    'brass': dict(lib='gold', grade=0.85, rough_add=0.1),
    'olive_wool': dict(lib='wool', tint=(0.30, 0.29, 0.12), keep=0.15),
    'hood_brown': dict(lib='wool', tint=(0.24, 0.17, 0.10), keep=0.2),
    'rust_cloth': dict(lib='linen', tint=(0.34, 0.12, 0.05), keep=0.15, flat=0.5),
    'robe_brown': dict(lib='wool', tint=(0.33, 0.25, 0.17), keep=0.2),
    'brown_wool': dict(lib='wool', tint=(0.22, 0.15, 0.09), keep=0.2),
    'mail': dict(lib='mail', grade=1.25, rough_add=0.22, metal=0.7),
    'purple_wool': dict(lib='wool', tint=(0.2, 0.1, 0.24), keep=0.1),
    'teal_coat': dict(lib='wool', tint=(0.05, 0.38, 0.38), keep=0.1),
    'night_wool': dict(lib='wool', tint=(0.08, 0.1, 0.16), keep=0.1),
    'mask_dark': dict(lib='linen', tint=(0.07, 0.09, 0.14), keep=0.1),
    'cyan_steel': dict(lib='steel', tint=(0.55, 0.8, 0.85), keep=0.3),
    'moss_plate': dict(lib='iron', tint=(0.17, 0.28, 0.12), keep=0.3),
    'bronze_dark': dict(lib='bronze', grade=0.7),
    'horn': dict(lib='leather_old', tint=(0.38, 0.29, 0.18), keep=0.4, rough_add=-0.1),
    'violet_wool': dict(lib='wool', tint=(0.22, 0.09, 0.42), keep=0.1),
    'robe_violet': dict(lib='cloth', tint=(0.22, 0.09, 0.42), keep=0.05, flat=0.7),
    'violet_dark': dict(lib='wool', tint=(0.13, 0.07, 0.2), keep=0.1),
    'shell': dict(lib='steel', tint=(0.4, 0.82, 0.88), keep=0.2),
    'crimson_plate': dict(lib='steel', tint=(0.62, 0.07, 0.05), keep=0.25),
    'red_wool': dict(lib='wool', tint=(0.25, 0.05, 0.04), keep=0.1),
    'gem_cyan': dict(lib='gem', tint=(0.1, 0.7, 0.8)),
}
BEARD_CHAIN = [dict(name='Beard', az=0, root=0.0, bones=2, fade=45)]
# long hair: five chains of three round the back and the sides, free below the ears; the fringe and the crown stay on the head
LONG_HAIR = [dict(name='HairBack', az=180, root=0.03), dict(name='HairBackL', az=125, root=0.03), dict(name='HairBackR', az=-125, root=0.03),
             dict(name='HairSideL', az=78, root=0.03, fade=36), dict(name='HairSideR', az=-78, root=0.03, fade=36)]
# a robe and a coat on chains from the hips (build_chars.py swing_chains; view.c SWING)
ROBE = [dict(name='Robe' + n, az=a, root=0.04, bones=4, fade=40, root_out=0.05, root_lift=0.06) for n, a in (('L', 80), ('BL', 130), ('B', 180), ('BR', -130), ('R', -80))]
COAT = [dict(name='Coat' + n, az=a, root=0.04, bones=3, fade=40, root_out=0.05, root_lift=0.06) for n, a in (('L', 75), ('BL', 125), ('B', 180), ('BR', -125), ('R', -75))]
TUNIC = lambda mat, **k: dict(asset='rehmanpolanski_viking_tunic', mat=mat, detail=k.get('detail', 0.35))
PANTS = lambda mat: dict(asset='rehmanpolanski_viking_pants', mat=mat, detail=0.4)
BOOTS = lambda mat: dict(asset='rehmanpolanski_viking_boots', mat=mat, detail=0.6, decimate=0.5)
OVER = {'rehmanpolanski_viking_pants': ['rehmanpolanski_viking_tunic', 'rehmanpolanski_viking_boots']}
FOE = dict(face=False, tex=1024, hands=0.35, body_decimate=0.55, gear_decimate=0.5)

SPECS = [
    # the wayfarer (player one): quick and light; copper hair tied back, a teal wool tunic under an amber leather
    # jerkin, plum leggings, tall brown boots, leather bracers and gloves, a belt with a pouch, one steel pauldron
    dict(name='wayfarer', scale=1.02, head_y=1.491, tex=2048, arm_out=8,
         macro=dict(gender=0.0, age=0.5, muscle=0.72, weight=0.42, proportions=1.0, height=0.6, cupsize=0.42, firmness=0.6),
         race={'caucasian': 0.92, 'african': 0.04, 'asian': 0.04},
         skin='young_caucasian_female', skin_tint=(0.66, 0.47, 0.37), iris=GREEN_EYE, eye_tex='green', brows='eyebrow001', lashes='eyelashes02',
         hair=dict(asset='ponytail01', color=(0.5, 0.17, 0.05)), brow_color=(0.36, 0.13, 0.05),
         hair_chains=[dict(name='HairLockL', az=168, root=-0.01, end=-0.13, bones=2, fade=30, width=30), dict(name='HairLockR', az=-168, root=-0.01, end=-0.13, bones=2, fade=30, width=30)],
         clothes=[dict(asset='rehmanpolanski_viking_tunic', mat='tunic_teal', detail=0.35),
                  dict(asset='rehmanpolanski_viking_pants', mat='leggings_plum', detail=0.4),
                  dict(asset='rehmanpolanski_viking_boots', mat='boot_brown', detail=0.6, decimate=0.5)],
         over={'rehmanpolanski_viking_pants': ['rehmanpolanski_viking_tunic', 'rehmanpolanski_viking_boots']},
         gloves=MATS['glove_brown'],
         gear=[dict(kind='jerkin', mat='leather_amber', open=11, bottom=-0.1, top=0.13, offset=0.007, flare=0.02, thick=0.004, rim=True, rim_mat='leather_dark', rim_r=0.004, rings=18, seams=(8, 3, True)),
               dict(kind='belt', mat='leather_dark', z=0.03, height=0.045, buckle_mat='steel', pouch=True),
               dict(kind='bracers', mat='leather_dark', offset=0.004, rim=True, rim_r=0.003),
               dict(kind='pauldrons', sides='L', mat='steel', rim_mat='steel_dark', size=0.9, layers=2, offset=0.014)]),
    # the warden (player two, and the keepers at the shrines in their own colours): broad and strong, a crimson tunic under a
    # steel breastplate and shoulders trimmed in brass, dark hair and a short beard
    dict(name='warden', scale=1.06, head_y=1.591, tex=2048, arm_out=9,
         macro=dict(gender=1.0, age=0.55, muscle=0.8, weight=0.55, proportions=1.0, height=0.6),
         race={'caucasian': 0.85, 'african': 0.05, 'asian': 0.1},
         skin='middleage_caucasian_male', skin_tint=(0.56, 0.39, 0.3), eye_tex='blue', brows='eyebrow009', lashes='eyelashes01',
         hair=dict(asset='short02', color=(0.13, 0.08, 0.05)), brow_color=(0.12, 0.07, 0.04),
         beard=dict(top=0.072, thick=0.0035, chin=0.007, density=1.1), beard_color=(0.14, 0.08, 0.05), beard_chains=BEARD_CHAIN,
         clothes=[dict(asset='rehmanpolanski_viking_tunic', mat='crimson_wool', detail=0.35),
                  dict(asset='rehmanpolanski_viking_pants', mat='navy_wool', detail=0.4),
                  dict(asset='rehmanpolanski_viking_boots', mat='boot_dark', detail=0.6, decimate=0.5)],
         over={'rehmanpolanski_viking_pants': ['rehmanpolanski_viking_tunic', 'rehmanpolanski_viking_boots']},
         gloves=MATS['glove_brown'],
         gear=[dict(kind='cuirass', mat='steel', bottom=-0.04, top=0.13, offset=0.012, thick=0.006, rim=True, rim_mat='brass', rim_r=0.006, rivets=0.05, ridge=0.012, rings=16),
               dict(kind='belt', mat='leather_dark', z=-0.02, height=0.05, buckle_mat='brass'),
               dict(kind='bracers', mat='steel', offset=0.005, rim=True, rim_mat='brass', rim_r=0.004),
               dict(kind='pauldrons', mat='steel', rim_mat='brass', size=1.0, layers=3, offset=0.016)]),
    # the guide: a weathered older traveller in a brown wool robe with its hood down, grey hair and beard (the hollow's
    # guide; tale.c tints the robe)
    dict(name='guide', scale=1.0, head_y=1.573, tex=1024, arm_out=8, hands=0.4,
         macro=dict(gender=1.0, age=0.78, muscle=0.55, weight=0.5, proportions=0.9, height=0.55),
         skin='old_caucasian_male', skin_tint=(0.54, 0.4, 0.33), eye_tex='grey', brows='eyebrow011', lashes='eyelashes01',
         hair=dict(asset='short04', color=(0.52, 0.5, 0.47)), brow_color=(0.5, 0.48, 0.45),
         beard=dict(top=0.075, thick=0.004, chin=0.012, density=1.2), beard_color=(0.55, 0.53, 0.5),
         clothes=[dict(asset='donitz_monk_robe', mat='robe_brown', detail=0.6, decimate=0.45), BOOTS('boot_dark')], cull_body=0.16,
         gloves=None, gear=[dict(kind='belt', mat='leather_dark', z=0.0, height=0.035, buckle_mat='iron', pouch=True)]),
    # hollow raiders: lean and quick, hooded, an olive tunic, a rust cloth over the face, amber eyes that burn
    dict(name='raider', scale=1.0, head_y=1.573, arm_out=8, **FOE,
         macro=dict(gender=1.0, age=0.45, muscle=0.68, weight=0.38, proportions=0.85, height=0.6),
         skin='young_caucasian_male', skin_tint=(0.5, 0.4, 0.36), eye_tex='brown', brows='eyebrow002', lashes='eyelashes01', glow_eyes=(1.0, 0.55, 0.08),
         clothes=[TUNIC('olive_wool'), PANTS('brown_wool'), BOOTS('boot_dark'), dict(asset='donitz_monk_robe_hood', mat='hood_brown', detail=0.6, decimate=0.4)],
         over=OVER, gloves=MATS['glove_brown'],
         gear=[dict(kind='mask', mat='rust_cloth', top=0.32, bottom=1.4),
               dict(kind='belt', mat='leather_dark', z=0.02, height=0.04, buckle_mat='iron'),
               dict(kind='bracers', mat='leather_dark', offset=0.004)]),
    # stone brutes: huge and grey-skinned, a bronze helm with a crest, heavy bronze shoulders and a breastplate over mail
    dict(name='brute', scale=1.3, head_y=1.591, arm_out=12, **{**FOE, 'body_decimate': 0.5},
         macro=dict(gender=1.0, age=0.6, muscle=1.0, weight=0.62, proportions=1.0, height=0.6),
         skin='middleage_caucasian_male', skin_tint=(0.5, 0.52, 0.52), skin_sat=0.3, eye_tex='brown', brows='eyebrow012', lashes='eyelashes01', glow_eyes=(1.0, 0.22, 0.08),
         clothes=[TUNIC('mail'), PANTS('purple_wool'), BOOTS('boot_dark')], over=OVER, gloves=MATS['glove_brown'],
         gear=[dict(kind='cuirass', mat='bronze', bottom=-0.03, top=0.13, offset=0.014, thick=0.007, rim=True, rim_mat='bronze_dark', rim_r=0.008, rivets=0.06, ridge=0.015, rings=14),
               dict(kind='belt', mat='leather_dark', z=-0.03, height=0.06, buckle_mat='bronze'),
               dict(kind='helm', mat='bronze', rim_mat='bronze_dark', style='crest', crest_mat='bronze_dark', offset=0.016),
               dict(kind='pauldrons', mat='bronze', rim_mat='bronze_dark', size=1.25, layers=3, offset=0.02),
               dict(kind='bracers', mat='bronze', offset=0.006, rim=True, rim_mat='bronze_dark', rim_r=0.005),
               dict(kind='greaves', mat='bronze', offset=0.008, rim=True, rim_mat='bronze_dark', rim_r=0.005)]),
    # tide lancers: tall and lean, a long open teal coat, a pale mane, a dark cloth over the face, eyes that burn cyan
    dict(name='lancer', scale=1.08, head_y=1.626, arm_out=8, **FOE,
         macro=dict(gender=1.0, age=0.4, muscle=0.62, weight=0.32, proportions=1.0, height=0.9),
         skin='young_caucasian_male', skin_tint=(0.55, 0.5, 0.54), skin_sat=0.6, eye_tex='ice', brows='eyebrow002', lashes='eyelashes01', glow_eyes=(0.15, 0.9, 1.0),
         hair=dict(asset='bob02', color=(0.72, 0.76, 0.82)), hair_chains=LONG_HAIR, skirt_chains=COAT,
         clothes=[TUNIC('night_wool'), PANTS('night_wool'), BOOTS('boot_dark')], over=OVER, gloves=MATS['glove_brown'],
         gear=[dict(kind='jerkin', mat='teal_coat', open=12, bottom=-0.04, top=0.14, offset=0.01, thick=0.004, rim=True, rim_mat='cyan_steel', rim_r=0.004, rings=14, seams=(6, 1, 1)),
               dict(kind='skirt', mat='teal_coat', top=0.06, hem=0.36, open=22, flare=0.1, offset=0.05),
               dict(kind='belt', mat='leather_dark', z=0.04, height=0.04, buckle_mat='cyan_steel'),
               dict(kind='mask', mat='mask_dark', top=0.32, bottom=1.4),
               dict(kind='pauldrons', sides='L', mat='cyan_steel', rim_mat='steel_dark', size=0.85, layers=2, offset=0.014)]),
    # the Thornwarden: a towering knight in moss-green plate over mail, a horned helm, eyes like lime lamps
    dict(name='thornwarden', scale=1.75, head_y=1.591, tex=2048, arm_out=13, hands=0.4, gear_decimate=0.7,
         macro=dict(gender=1.0, age=0.6, muscle=1.0, weight=0.62, proportions=1.0, height=0.6),
         skin='middleage_caucasian_male', skin_tint=(0.42, 0.46, 0.36), skin_sat=0.6, eye_tex='green', brows='eyebrow012', lashes='eyelashes01', glow_eyes=(0.6, 1.0, 0.15),
         clothes=[TUNIC('mail'), PANTS('brown_wool'), BOOTS('boot_dark')], over=OVER, gloves=MATS['glove_brown'],
         gear=[dict(kind='cuirass', mat='moss_plate', bottom=-0.03, top=0.13, offset=0.014, thick=0.007, rim=True, rim_mat='bronze_dark', rim_r=0.008, rivets=0.06, ridge=0.016, rings=14),
               dict(kind='belt', mat='leather_dark', z=-0.03, height=0.06, buckle_mat='bronze_dark'),
               dict(kind='helm', mat='moss_plate', rim_mat='bronze_dark', style='horns', horn_mat='horn', horn_len=0.2, offset=0.016),
               dict(kind='pauldrons', mat='moss_plate', rim_mat='bronze_dark', size=1.3, layers=3, offset=0.02),
               dict(kind='bracers', mat='moss_plate', offset=0.006, rim=True, rim_mat='bronze_dark', rim_r=0.005),
               dict(kind='greaves', mat='moss_plate', offset=0.008, rim=True, rim_mat='bronze_dark', rim_r=0.005)]),
    # the Tidecaller: tall, a violet robe to the floor open down the front, silver hair, a circlet of shell points, cyan
    # shoulder shells, violet eyes that glow
    dict(name='tidecaller', scale=1.5, head_y=1.544, tex=2048, arm_out=9, hands=0.4, gear_decimate=0.7,
         macro=dict(gender=0.0, age=0.55, muscle=0.55, weight=0.4, proportions=1.0, height=0.9, cupsize=0.4, firmness=0.6),
         skin='young_caucasian_female', skin_tint=(0.6, 0.6, 0.66), skin_sat=0.5, eye_tex='grey', iris=(0.6, 0.35, 0.95), brows='eyebrow006', lashes='eyelashes02', glow_eyes=(0.7, 0.35, 1.0),
         hair=dict(asset='bob01', color=(0.6, 0.66, 0.78), decimate=0.55), brow_color=(0.45, 0.48, 0.58), hair_chains=LONG_HAIR, skirt_chains=ROBE,
         clothes=[TUNIC('violet_dark'), PANTS('violet_dark'), BOOTS('boot_dark')], over=OVER, gloves=None,
         gear=[dict(kind='jerkin', mat='violet_wool', open=10, bottom=-0.04, top=0.14, offset=0.01, thick=0.004, rim=True, rim_mat='shell', rim_r=0.004, rings=14, seams=(6, 1, 1)),
               dict(kind='skirt', mat='robe_violet', top=0.06, hem=0.035, open=20, flare=0.08, offset=0.05),
               dict(kind='belt', mat='leather_dark', z=0.04, height=0.035, buckle_mat='shell'),
               dict(kind='pauldrons', mat='shell', rim_mat='steel', size=0.95, layers=2, offset=0.016),
               dict(kind='crown', mat='shell', points=7, height=0.045, spike=1.1, gem_mat='gem_cyan', above=0.03)]),
    # the Ember King: the biggest, gold and crimson plate over mail, a crowned gold helm, a dark red beard, eyes like coals
    # (his crimson cape is cloth in the game: view.c CAPE)
    dict(name='emberking', scale=1.95, head_y=1.591, tex=2048, arm_out=13, hands=0.4, gear_decimate=0.7,
         macro=dict(gender=1.0, age=0.7, muscle=1.0, weight=0.64, proportions=1.0, height=0.6),
         skin='middleage_caucasian_male', skin_tint=(0.52, 0.36, 0.3), eye_tex='brown', brows='eyebrow012', lashes='eyelashes01', glow_eyes=(1.0, 0.42, 0.05),
         beard=dict(top=0.075, thick=0.004, chin=0.007, density=1.2), beard_color=(0.3, 0.07, 0.03), beard_chains=[dict(BEARD_CHAIN[0], end=-0.07)],
         clothes=[TUNIC('mail'), PANTS('red_wool'), BOOTS('boot_dark')], over=OVER, gloves=MATS['glove_brown'],
         gear=[dict(kind='cuirass', mat='crimson_plate', bottom=-0.03, top=0.13, offset=0.014, thick=0.007, rim=True, rim_mat='gold', rim_r=0.008, rivets=0.06, ridge=0.016, rings=14),
               dict(kind='belt', mat='leather_dark', z=-0.03, height=0.06, buckle_mat='gold'),
               dict(kind='helm', mat='gold', rim_mat='gold', style='plain', offset=0.016),
               dict(kind='crown', mat='gold', points=8, height=0.045, spike=1.0, gem_mat='gem_red', above=0.04, offset=0.012),
               dict(kind='pauldrons', mat='gold', rim_mat='crimson_plate', size=1.35, layers=3, offset=0.02),
               dict(kind='bracers', mat='gold', offset=0.006, rim=True, rim_mat='crimson_plate', rim_r=0.005),
               dict(kind='greaves', mat='gold', offset=0.008, rim=True, rim_mat='crimson_plate', rim_r=0.005)]),
]
