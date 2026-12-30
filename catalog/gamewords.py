"""The game's own words, and what Ace calls them. Used by sorting.py.

evidence/words/ has three small tables found by hashing words from the local sources (the game stores joaat(word)):
categories.json {hash: [word, where the word was found]}, values.json [[hash, word]], tags.txt 'hash word [field]'"""
import json, pathlib, re
HERE = pathlib.Path(__file__).resolve().parent / 'evidence/words'


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) * 1025 & 0xffffffff
        h ^= h >> 6
    h = h * 9 & 0xffffffff
    h ^= h >> 11
    return h * 32769 & 0xffffffff


# ------------------------------------------------------------ names of the categories: word whose joaat is the value
JUNK = {'decalarmbreasts', 'mud_gunshot_bodylower_lt', 'detail_bruises_thighs_lt', 'bandages_subtle_chin_r'}      # chance hits: they do not fit the family tag
CAT = {int(h, 16): n for h, (n, _) in json.loads((HERE / 'categories.json').read_text()).items() if n not in JUNK}
MORE = '''skin_doll_legs bodypaint_narcos_legs bodypaint_narcos_body complexion_bodyhair_body complexion_red_head skin_doll_body complexion_red_body
complexion_leather_body complexion_bodyhair_legs complexion_red_legs complexion_tired_head complexion_leather_legs skin_doll_head complexion_leather_head
complexion_blush_head bodypaint_legs cocaine_body bodypaint_body accident_head bodypaint_head accident_legs cocaine_head accident_body
feather_head feather_tail feather_neck fish_gill furbody haircapscolor genitalhair genitalhaircolor makeupbodyglitter tattoofacemustache bodylowersi bodyuppersi
bodylowersk bodyuppersk tattoofacecheekbonelt tattoofacecheekbonert tattoocheekbonelt tattooleguprrtltbck bodyfirstperson gorehead goreleftforearm gorerightforearm gorerighthand gorerightarm gorelefthand gorerightfoot goreleftcalf goreleftarm armorloadout'''.split()
CAT.update({joaat(n): n for n in MORE})
assert all(joaat(w) == h for h, w in CAT.items())

# ------------------------------------------------------------ values of the tags
VAL = {}
for line in (HERE / 'tags.txt').read_text(encoding='utf-8').splitlines():
    if m := re.match(r'([0-9a-f]{8}) (\S+) \[', line):
        VAL[int(m[1], 16)] = m[2]
CHANCE = {'specialcasechuggernaut', 'romero_drawstring', 'dfa_keeper', 'twinkle_hula', 'sawdust_efa', 'enemyseptum', 'propjumpsuit_edb'}
for h, s in json.loads((HERE / 'values.json').read_text()):
    if s not in CHANCE:
        assert joaat(s) == int(h, 16)
        VAL.setdefault(int(h, 16), s)

# ------------------------------------------------------------ category word -> Ace's group, for garments, body parts, grooming and grooming colours
G = {'hats': 'Hats and caps', 'haircaps': 'Hats and caps', 'fitted': 'Hats and caps', 'bandanas': 'Hats and caps', 'helmets': 'Helmets', 'schelmet': 'Helmets', 'masks': 'Masks', 'wraps': 'Masks', 'shades': 'Glasses',
     'specs': 'Glasses', 'goggles': 'Glasses', 'shoes': 'Shoes', 'boots': 'Shoes', 'socks': 'Socks', 'tshirts': 'T-shirts and tops', 'tanktops': 'T-shirts and tops', 'basetops': 'T-shirts and tops', 'bodice': 'T-shirts and tops',
     'shirts': 'Shirts', 'sweatshirts': 'Sweatshirts', 'hoodies': 'Hoodies', 'jackets': 'Jackets and coats', 'coats': 'Jackets and coats', 'gilets': 'Vests', 'vests': 'Vests', 'pants': 'Pants', 'basebottoms': 'Pants', 'shorts': 'Shorts',
     'skirts': 'Skirts', 'dress': 'Dresses and jumpsuits', 'fullbody': 'Coveralls', 'costume': 'Coveralls', 'bras': 'Bras and bikini tops', 'bodysuit': 'Bras and bikini tops', 'undies': 'Underwear and bikini bottoms',
     'lingerie': 'Underwear and bikini bottoms', 'swimsuit': 'Underwear and bikini bottoms', 'necklaces': 'Necklaces and chains', 'bodychains': 'Necklaces and chains', 'bracelets': 'Bracelets', 'braceletleft': 'Bracelets', 'watches': 'Watches',
     'rings': 'Rings', 'piercings': 'Piercings and earrings', 'bodypiercings': 'Piercings and earrings', 'gloves': 'Gloves', 'headphones': 'Headphones', 'neckwear': 'Accessories', 'backpacks': 'Bags', 'armortorso': 'Body armor',
     'armorleg': 'Body armor', 'armorarm': 'Body armor', 'fingernails': 'Nails', 'toenails': 'Nails', 'teethaccs': 'Grills', 'schorns': 'Hats and caps', 'heads': 'Heads', 'beltattachments': 'Other pieces', 'badges': 'Other pieces',
     'tags': 'Other pieces', 'aprons': 'Other pieces', 'towel': 'Other pieces', 'holstersshoulder': 'Other pieces', 'holstersleg': 'Other pieces', 'medical': 'Other pieces', 'beltbuckles': 'Other pieces', 'tapes': 'Other pieces',
     'patches': 'Other pieces', 'suspenders': 'Other pieces', 'wigs': 'Other pieces', 'lights': 'Other pieces', 'pins': 'Other pieces', 'anklets': 'Other pieces', 'slings': 'Other pieces', 'armorloadout': 'Other pieces', 'hairaccs': 'Hats and caps'}
B = {'eyes': 'Eyes', 'eyecaps': 'Eyes', 'heads': 'Heads', 'teeth': 'Teeth', 'teethaccs': 'Grills', 'bodyuppers': 'Body parts', 'bodylowers': 'Body parts', 'bodygenitals': 'Body parts', 'bodyfirstperson': 'Body parts'}
GR = {'hair': 'Hairstyles', 'beard': 'Beards', 'mustache': 'Beards', 'chops': 'Beards', 'stubble': 'Beards', 'brows': 'Eyebrows', 'lashes': 'Eyelashes', 'makeupbrows': 'Make-up', 'makeuplashes': 'Make-up',
      'chesthair': 'Body hair', 'bodyhair': 'Body hair', 'leghair': 'Body hair', 'armpithair': 'Body hair', 'genitalhair': 'Body hair'}
GC = {'haircolor': 'Hair colors', 'haircapscolor': 'Hair colors', 'beardcolor': 'Beard and brow colors', 'browscolor': 'Beard and brow colors', 'chopscolor': 'Beard and brow colors', 'mustachecolor': 'Beard and brow colors',
      'lashescolor': 'Hair colors', 'makeuplashescolor': 'Make-up', 'bodyhaircolor': 'Body hair', 'leghaircolor': 'Body hair', 'chesthaircolor': 'Body hair', 'armpithaircolor': 'Body hair', 'genitalhaircolor': 'Body hair'}

# ------------------------------------------------------------ words for the names
COL = {'grey': 'Gray', 'heather_grey': 'Heather gray', 'multi_colored': 'Multicolored', 'dark_blue': 'Dark blue', 'multi': 'Multicolored'}
FAB = {'denim': 'denim', 'canvas': 'canvas', 'leather': 'leather', 'silk': 'silk', 'nylon': 'nylon', 'sequin': 'sequin', 'cotton_heavy': 'cotton', 'cotton_light': 'cotton', 'polyester_light': 'polyester', 'satin': 'satin', 'linen': 'linen',
       'rubber': 'rubber', 'flannel': 'flannel', 'neoprene': 'neoprene', 'kevlar': 'kevlar', 'latex': 'latex', 'lace': 'lace', 'velvet': 'velvet', 'suede': 'suede', 'crochet': 'crochet', 'fur': 'fur', 'chiffon': 'chiffon', 'jacquard': 'jacquard', 'ripstop': 'ripstop', 'snakeskin': 'snakeskin', 'fishnet': 'fishnet'}
SKIP = {'generic', 'xxx', 'eyes', 'world', 'cs', 'custom', 'regular', 'standard', 'default', 'natural', 'mid', 'eyeglasses', 'name', 'weird_item', 'open', 'closed', 'costume', 'hair', 'other', 'full', 'base', 'assort', 'rhand', 'lforearm', 'rforearm', 'head', 'piercings', 'multi', 'costume'}
NICE = {'ice': 'iced', 'crewneck': 'crewneck', 'vneck': 'v-neck', 'flipflops': 'flip-flops', 'courts': 'court sneakers', 'cateye': 'cat-eye', 'hitop': 'high-top', 'aviators': 'aviator', 'capcasual': 'casual', 'caparmy': 'army', 'stache': 'mustache-style', 'fannypack': 'fanny pack',
        'swatgeneric': 'SWAT', 'policegeneric': 'police', 'policeofficer': 'police officer', 'nolapel': 'no-lapel', 'gstring': 'g-string', 'shawlcollar': 'shawl-collar', 'over': 'over-ear', 'sun': 'summer', 'showercap': 'shower cap', 'facemask': 'face mask', 'hotpants': 'hot pants',
        'buzzcut': 'buzz cut', 'boxbraid': 'box braid', 'frenchbraid': 'French braid', 'dutchbraid': 'Dutch braid', 'soulpatch': 'soul patch', 'halfbun': 'half bun', 'flattop': 'flat top', 'combover': 'comb-over', 'topknot': 'top knot', 'offshoulder': 'off-shoulder',
        'neckgaiter': 'neck gaiter', 'sailortie': 'sailor tie', 'pussybow': 'bow-neck', 'flatcap': 'flat cap', 'bowtie': 'bow tie', 'zipneck': 'zip-neck', 'bodybuilder': 'big', 'fullcup': 'full-cup', 'fingerwave': 'finger wave', 'hipshorts': 'hip shorts', 'motorcross': 'motocross'}
NICE |= {'swat': 'SWAT', 'cuban': 'Cuban', 'hawaiian': 'Hawaiian', 'chelsea': 'Chelsea', 'bermuda': 'Bermuda', 'oxford': 'Oxford'}
# a style that is a thing itself takes the place of the noun
THING = {'jeans', 'chinos', 'sneakers', 'court sneakers', 'flip-flops', 'sandals', 'loafers', 'slippers', 'slides', 'clogs', 'brogues', 'cardigan', 'blazer', 'blouse', 'beanie', 'fedora', 'balaclava', 'bandana', 'briefs', 'boxers', 'thong', 'cravat', 'bow tie', 'romper', 'jumpsuit',
         'playsuit', 'leggings', 'overalls', 'boilersuit', 'choker', 'bangle', 'fanny pack', 'shower cap', 'face mask', 'hot pants', 'tunic', 'mustache-style', 'henley', 'robe', 'nightgown', 'corset', 'bustier', 'g-string', 'stethoscope', 'flight suit', 'wingsuit', 'neck gaiter', 'half bun', 'top knot'}
NOUN = {'hats': 'hat', 'fitted': 'fitted hat', 'bandanas': 'bandana', 'helmets': 'helmet', 'schelmet': 'costume helmet', 'masks': 'mask', 'wraps': 'face or head wrap', 'shades': 'sunglasses', 'specs': 'glasses', 'goggles': 'goggles', 'shoes': 'shoes', 'boots': 'boots',
        'socks': 'socks', 'tshirts': 't-shirt', 'tanktops': 'tank top', 'basetops': 'under-top', 'bodice': 'bodice', 'shirts': 'shirt', 'sweatshirts': 'sweatshirt', 'hoodies': 'hoodie', 'jackets': 'jacket', 'coats': 'coat', 'gilets': 'sleeveless jacket', 'vests': 'vest',
        'pants': 'pants', 'basebottoms': 'tights', 'shorts': 'shorts', 'skirts': 'skirt', 'dress': 'dress', 'fullbody': 'coverall', 'costume': 'costume', 'bras': 'bra or bikini top', 'bodysuit': 'bodysuit', 'undies': 'underwear', 'lingerie': 'lingerie', 'swimsuit': 'swimwear',
        'necklaces': 'necklace', 'bodychains': 'body chain', 'bracelets': 'bracelet, right', 'braceletleft': 'bracelet, left', 'watches': 'watch', 'rings': 'ring', 'piercings': 'piercing', 'bodypiercings': 'body piercing', 'gloves': 'gloves', 'headphones': 'headphones',
        'neckwear': 'tie or neckwear', 'backpacks': 'backpack', 'armortorso': 'body armor', 'armorleg': 'leg armor', 'armorarm': 'arm armor', 'fingernails': 'fingernails', 'toenails': 'toenails', 'teethaccs': 'grill', 'schorns': 'costume horns', 'heads': 'head',
        'beltattachments': 'belt piece', 'badges': 'badge', 'tags': 'name tag', 'aprons': 'apron', 'towel': 'towel', 'holstersshoulder': 'shoulder holster', 'holstersleg': 'leg holster', 'medical': 'bandage or medical piece', 'beltbuckles': 'belt buckle', 'tapes': 'body tape',
        'patches': 'patch', 'suspenders': 'suspenders', 'wigs': 'wig', 'lights': 'lamp', 'pins': 'pin', 'anklets': 'anklet', 'slings': 'sling', 'armorloadout': 'armor pouch', 'hairaccs': 'hair accessory', 'scmouth': 'costume mouth', 'scextra': 'costume extra',
        'specialcase': 'special costume piece', 'gorehead': 'wound, head', 'goreleftforearm': 'wound, left forearm', 'gorerightforearm': 'wound, right forearm', 'gorerighthand': 'wound, right hand', 'gorelefthand': 'wound, left hand', 'gorerightarm': 'wound, right arm',
        'goreleftarm': 'wound, left arm', 'gorerightfoot': 'wound, right foot', 'goreleftcalf': 'wound, left calf', 'eyes': 'eyes', 'eyecaps': 'eye cover', 'teeth': 'teeth', 'bodyuppers': 'upper body', 'bodylowers': 'lower body', 'bodygenitals': 'body part',
        'bodyfirstperson': 'first-person body', 'hair': 'hairstyle', 'beard': 'beard', 'mustache': 'mustache', 'chops': 'sideburns', 'stubble': 'stubble', 'brows': 'eyebrows', 'lashes': 'eyelashes', 'makeupbrows': 'eyebrow make-up', 'makeuplashes': 'eyelash make-up',
        'chesthair': 'chest hair', 'bodyhair': 'body hair', 'leghair': 'leg hair', 'armpithair': 'armpit hair', 'genitalhair': 'pubic hair', 'haircolor': 'hair color', 'haircapscolor': 'hair cap color', 'beardcolor': 'beard color', 'browscolor': 'eyebrow color',
        'chopscolor': 'sideburns color', 'mustachecolor': 'mustache color', 'lashescolor': 'eyelash color', 'makeuplashescolor': 'eyelash make-up color', 'bodyhaircolor': 'body hair color', 'leghaircolor': 'leg hair color', 'chesthaircolor': 'chest hair color',
        'armpithaircolor': 'armpit hair color', 'genitalhaircolor': 'pubic hair color', 'skintone': 'skin tone', 'makeuplipstick': 'lipstick', 'makeupfacefull': 'full-face make-up', 'makeupeyeliner': 'eyeliner', 'makeupeyeshadow': 'eyeshadow', 'makeupbodyglitter': 'body glitter'}
SIDE = {'lt': 'left', 'rt': 'right', 'ctr': 'middle', 'bck': 'back side', 'frt': 'front side', 'out': 'outer side', 'inn': 'inner side', 'lwr': 'lower', 'upr': 'upper', 'mid': 'middle', 'full': 'whole', 'ltout': 'left outer'}
PART = [('facecheekbone', 'cheek'), ('cheekbone', 'cheek'), ('armelbow', 'elbow'), ('armshoulder', 'shoulder'), ('armsleeve', 'arm sleeve'), ('armlwr', 'forearm'), ('armupr', 'upper arm'), ('backlwr', 'lower back'), ('backupr', 'upper back'), ('backmid', 'middle of back'), ('back', 'back'), ('bodylwr', 'lower body'),
        ('bodyupr', 'upper body'), ('body', 'body'), ('butt', 'butt'), ('chest', 'chest'), ('collar', 'collarbone'), ('facebrow', 'eyebrow'), ('facecheek', 'cheek'), ('facechin', 'chin'), ('faceear', 'beside the ear'), ('faceforehead', 'forehead'), ('facejaw', 'jaw'),
        ('facemustache', 'upper lip'), ('facetemple', 'temple'), ('facelwr', 'lower face'), ('face', 'face'), ('feet', 'foot'), ('forehead', 'forehead'), ('handfingers', 'fingers'), ('hand', 'hand'), ('head', 'head'), ('hip', 'hip'), ('leglwr', 'lower leg'), ('legsleeve', 'leg sleeve'),
        ('legupr', 'thigh'), ('neck', 'neck'), ('ribs', 'ribs'), ('stomach', 'belly'), ('torso', 'torso'), ('wrist', 'wrist')]

# places whose word does not fit everything in them. In the game f66a1dc0 of the first is on the stomach, and e267b179 of the
# second is a face tattoo, not one of the brow. Nobody has seen the other 81 and 7: so a name that holds for all of them
SEEN = {'tattoochestfull': 'chest or belly', 'tattoofacebrowrt': 'face'}
# Two tattoos sit somewhere else than the game's word says: seen in the game. The words are "right thigh" and "left ribs". That is no rule for the other
# tattoos there: left and right agree in the other tattoos that were looked at, and in 14 of Save Garage's 15 places
SEEN_TATTOO = {'cb2d9dcc': 'left leg', 'ec17d8c8': 'right leg'}


def tattoo_place(w):
    if w in SEEN:
        return SEEN[w]
    w = w[6:]
    for a, b in PART:
        if w.startswith(a):
            r = [SIDE[x] for x in re.findall('lt|rt|ctr|bck|frt|out|inn|lwr|upr|mid|full', w[len(a):])]
            first = [x for x in r if x in ('left', 'right')]
            both = len(first) == 2 and first[0] != first[1]
            return ' '.join((['left and right'] if both else first[:1]) + [b]) + ''.join(', ' + x for x in dict.fromkeys(r) if x not in ('left', 'right'))
    return None


ZONE = {'head': 'face', 'body': 'body', 'legs': 'legs'}
MARKS = {'pigment_moles': 'Moles', 'pigment_freckles': 'Freckles', 'pigment_liverspots': 'Age spots', 'pigment_vitiligo': 'Vitiligo', 'combo': 'Mixed skin marks', 'scars': 'Scars', 'bruise': 'Bruises', 'blood': 'Blood', 'damage': 'Injuries', 'complexion_acne': 'Acne',
         'complexion_stretchmarks': 'Stretch marks', 'complexion_cellulite': 'Cellulite', 'complexion_eczema': 'Eczema', 'cuts': 'Cuts', 'scratches_hands': 'Scratched hands', 'complexion_bodyhair': 'Fine body hair', 'complexion_red': 'Red skin',
         'complexion_leather': 'Leathery skin', 'complexion_tired': 'Tired skin', 'complexion_blush': 'Blush', 'skin_doll': 'Doll skin', 'bodypaint': 'Body paint', 'bodypaint_narcos': 'Narcos body paint', 'accident': 'Accident wounds', 'cocaine': 'White powder'}
