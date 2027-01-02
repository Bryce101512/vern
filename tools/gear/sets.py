"""What is made, and which picture it shares with what."""
import importlib.util, os, sys

FINE, PROPS = 0, 1
MODELS = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'models')


def shapes(name):
    """One of tools/models/*.py, under a name of its own."""
    sys.path.insert(0, MODELS)
    if name == 'parts' and 'guns' not in sys.modules: pass
    spec = importlib.util.spec_from_file_location('shapes_' + name, os.path.join(MODELS, name + '.py'))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def groups(get):
    import guns as G
    ours = sys.modules['guns']
    k = shapes('guns')
    sys.modules['guns'] = k          # tools/models/parts.py asks for it by this name
    a = shapes('parts')
    o = shapes('street')
    sys.modules['guns'] = ours
    import nature as N
    import props as P
    import soldier as S
    import cars as C
    import traffic as T
    import tank as A
    plain = lambda p_parts, how={}: (*p_parts, how)

    def wood_and_leaves(name, label, size, **kw):
        """A plant needs two pictures: this makes both, and hands them out one by one."""
        made = {}
        def both():
            if not made: made['q'], made['p'], made['woods'], made['leaves'] = N.plant(name, get, size=1024, **kw)
            return made
        def wood(size): m = both(); return m['q'], {label + 'Wood': None}, {label + 'Wood': {'lods': m['woods']}}
        def leaves(size): m = both(); return m['p'], {label + 'Leaves': None}, {label + 'Leaves': {'lods': m['leaves'], 'leaves': True}}
        return [(label.lower() + '_wood', PROPS, wood), (label.lower() + '_leaves', PROPS, leaves)]

    return [
        ('rifle', FINE, lambda size: plain(G.rifle(get, size), {'RifleBolt': {'steps': [(1, 0), (1, 0), (0.5, 0.002)]}})),
        ('pistol', FINE, lambda size: plain(G.from_kit([k.pistol, k.pistol_slide, k.pistol_mag], size, get, seed=11, rename={'GunPistol': 'Pistol', 'GunPistolSlide': 'PistolSlide', 'GunPistolMag': 'PistolMag'}))),
        ('shotgun', FINE, lambda size: plain(G.from_kit([k.shotgun, k.shotgun_pump, k.shotgun_shell], size, get, seed=21, rename={'GunShotgun': 'Shotgun', 'GunShotgunPump': 'ShotgunPump', 'GunShell': 'ShotgunShell'}))),
        ('launcher', FINE, lambda size: plain(G.from_kit([k.launcher, k.rocket], size, get, seed=31, rename={'GunLauncher': 'Launcher', 'GunRocket': 'Rocket'}))),
        ('fittings', FINE, lambda size: plain(G.from_kit([a.dot_sight, a.holo_sight, a.scope, a.suppressor, a.grip, a.light, a.laser, k.frag, k.smoke, k.lever, k.ring, k.minigun, k.minigun_barrels], size, get, seed=41,
                                                         weight={'GunMinigun': 0.4, 'GunMinigunBarrels': 0.4, 'PartDot': 1.2, 'PartHolo': 1.2},
                                                         rename={'PartDot': 'DotSight', 'PartHolo': 'HoloSight', 'PartScope': 'Scope', 'PartSuppressor': 'Suppressor', 'PartGrip': 'Foregrip', 'PartLight': 'Flashlight', 'PartLaser': 'LaserBox',
                                                                 'GrenadeFrag': 'FragBody', 'GrenadeSmoke': 'SmokeBody', 'GrenadeLever': 'SafetyLever', 'GrenadeRing': 'SafetyRing', 'GunMinigun': 'Minigun', 'GunMinigunBarrels': 'MinigunBarrels'}))),
        ('soldier_west', FINE, lambda size: (S.painted(get, size, S.west), {}, {})),
        ('soldier_east', FINE, lambda size: (S.painted(get, size, S.east), {}, {})),
        ('hatch', FINE, lambda size: T.car('Hatch', C.Hatch, size, 'KLR 4821', (7000, 2000, 500), True)),
        ('squad_body', FINE, lambda size: T.squad_body(size)),
        ('squad_kit', FINE, lambda size: T.squad_kit(size, get)),
        ('chopper_body', FINE, lambda size: T.chopper_body(size)),
        ('chopper_kit', FINE, lambda size: T.chopper_kit(size, get)),
        ('tank_hull', FINE, lambda size: plain(A.hull_pictures(size, get), {'TankLink': {'steps': [(1, 0), (0.40, 0.014), (0.10, 0.060)]}, 'TankSprocket': {'steps': [(1, 0), (0.35, 0.014), (0.08, 0.070)]}, 'TankWheel': {'steps': [(1, 0), (0.32, 0.010), (0.07, 0.045)]}})),
        ('tank_turret', FINE, lambda size: plain(A.turret_pictures(size, get))),
        ('tank_room', FINE, lambda size: plain(A.room_pictures(size, get))),
    ] + wood_and_leaves('tree_small_02', 'StreetTree', 1024, height=7.5, wood=(2600, 900, 260)) \
      + wood_and_leaves('jacaranda_tree', 'BroadTree', 1024, height=10, counts=(520, 200, 64), wood=(3600, 1200, 300), green=(0.66, 0.80, 0.74), ragged=0.65) \
      + wood_and_leaves('fir_tree_01', 'FirTree', 1024, height=14, counts=(520, 200, 64), wood=(2200, 800, 200), part='fir_tree_01_a', trunk='trunk_a', branches='bark', leaves='twig', green=(0.70, 0.78, 0.72), ragged=0.25) \
      + wood_and_leaves('searsia_lucida', 'Bush', 1024, height=1.9, counts=(260, 100, 30), wood=(900, 300, 60), part='searsia_lucida_a', trunk='searsia_lucida', branches='twigs', leaves='leaves') + [
        ('barrier', PROPS, lambda size: plain(P.together(size, [('RoadBarrier', dict(of='concrete_road_barrier_02', clean=0.35))]), {'RoadBarrier': {'counts': (2600, 700, 120)}})),
        ('utility', PROPS, lambda size: plain(P.together(size, [('UtilityBox', dict(of='utility_box_02', clean=0.85, tint=(0.95, 1.0, 1.05)))]), {'UtilityBox': {'counts': (2500, 600, 100)}})),
        ('kitted', PROPS, lambda size: plain(G.from_kit([o.wheelie_bin, o.hard_case, o.traffic_light, o.bollard], size, get, seed=51, light=0.25, edge=0.006, round_=0.003, wear=0.15, dust=0.5, along=(0, 1, 0), weight={'TrafficLight': 0.55, 'HardCase': 1.2}))),
        ('street', PROPS, lambda size: plain(P.together(size, [
            ('Hydrant', dict(of='fire_hydrant', parts=['fire_hydrant', 'fire_hydrant_cap_01', 'fire_hydrant_cap_02', 'fire_hydrant_cap_03'], clean=0.5)),
            ('JerryCan', dict(of='metal_jerrycan_green', clean=0.7)),
            ('Drum', dict(of='Barrel_02', clean=0.4)),
            ('AirConditioner', dict(of='exterior_aircon_unit', parts=['exterior_aircon_unit'], flat=True, leave=('unit_02',), clean=0.5))]),
            {'Hydrant': {'counts': (3000, 700, 140)}, 'JerryCan': {'counts': (2000, 520, 110)}, 'Drum': {'counts': (1400, 420, 110)}, 'AirConditioner': {'counts': (2800, 600, 90)}})),
        ('yard', PROPS, lambda size: plain(P.together(size, [('Tyre', dict(of='old_tyre', flat=True)), ('TrashBag', dict(of='trashbag')), ('CardboardBox', dict(of='cardboard_box_01')), ('PlasticCrate', dict(of='plastic_crate_02'))]),
            {'Tyre': {'counts': (1300, 420, 110)}, 'TrashBag': {'counts': (2000, 600, 150)}, 'CardboardBox': {'counts': (1400, 320, 70)}, 'PlasticCrate': {'counts': (3600, 900, 120)}})),
        ('generator', PROPS, lambda size: plain(P.together(size, [('Generator', dict(of='portable_generator', clean=0.3))]), {'Generator': {'counts': (6000, 1500, 300)}})),
        ('sedan', PROPS, lambda size: T.car('Sedan', C.Sedan, size, 'VMD 7306', (7000, 1900, 480))),
        ('suv', PROPS, lambda size: T.car('Suv', C.Suv, size, 'RHS 1594', (7000, 1900, 480))),
        ('wheels', PROPS, lambda size: T.wheels(size, C.Wheel, 'CarWheel')),
        ('offroad', PROPS, lambda size: T.wheels(size, C.OffroadWheel, 'OffroadWheel', (5000, 1100, 110), (0.0090, 0.028, 0.100))),
    ]
