"""Compare one set of expressions against upstream libGDX and a portable ZX client."""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
import math
import os
import platform
import zipfile
import re
import shutil
from decimal import Decimal, InvalidOperation
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory, mkdtemp
from verification import Verification, active, key, publish
import urllib.request
import arrays_cases
import bits_cases
import queue_cases
import iterator_cases
import ranking_cases
import array_iteration_cases
import set_cases
import ordered_cases
import pooled_list_cases
import array_map_cases
import sorted_list_cases
import unicode_cases
import vector_cases
import vector4_cases
import random_cases
import array_random_cases
import array_text_cases
import rectangle_cases
import collision_cases
import frustum_cases
import affine_cases
import matrix_cases
import matrix4_cases
import quaternion_cases
import gl_cases
import geometry_cases
import polygon_cases
import math_cases
import interpolation_cases
import counter_cases
import distribution_cases
import contracts_cases
import collections_cases
import container_cases
import algorithm_cases
import collection_type_cases
import array_extra_cases
import color_cases
import records_cases
import scene_cases
import scene_type_cases
import action_cases
import layout_cases
import asset_cases
import light_cases
import listener_cases
import xml_cases
import dispatch_cases
import input_cases
import material_cases
import surface_cases
import bundle_cases
import mesh_cases
import tree_cases
import camera_cases
import instance_cases
import curve_cases
import http_cases
import processor_cases
import encoding_cases
import writer_cases
import control_cases
import spawn_cases
import table_cases
import type_cases
import math_type_cases
import decal_cases
import texture_cases
import region_cases
import tiled_cases
import polygon_sprite_cases
import nine_patch_cases
import drawable_cases
import shader_cases
import builder_cases
import mesh_data_cases
import uniform_cases
import font_cases
import bitmap_cases
import atlas_cases
import viewport_cases
import scroll_cases
import profile_cases
import panel_cases
import selection_cases
import array_selection_cases
import button_cases
import image_button_cases
import text_button_cases
import list_cases
import select_box_cases
import text_field_cases
import draw_cases
import scene_tree_cases
import window_cases
import app_cases
import tooltip_cases
import gesture_cases
import text_area_cases
import scene_base_cases
import shape_cases
import batch_cases
import particle_effect_cases
import button_group_cases
import touchpad_cases
import stage_cases
import skin_cases
import slider_cases
import label_cases
import number_utils_cases
import sprite_cases
import spatial_cases
import heap_cases
import vertex_cases
import intersect_cases
import ray_cases
import clip_cases
import pool_cases
import point_set_cases
import json_cases
import json_parse_cases
import file_cases
import xml_io_cases
import service_cases
import data_cases
import lzma_cases
import identity_cases
import map_view_cases
import char_stream_cases
import controller_cases
import channel_cases
import buffer_cases
import model_draw_cases
import frame_cases
import loaded_cases
import manager_cases
import model_file_cases
import json_object_cases
import particle_batch_cases
import particle_saving_cases
import skin_file_cases
import map_file_cases
import device_cases
import network_cases
import reflect_cases
import pixmap_cases
import particle3d_cases
import particle_cases
import widget_cases
import object_array_cases

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
VERSION = '1.14.2'
CORE_IDS = 14_986
CORE_ID_SHA = '721f75c1e80bf5f9d057a767bc67f264edf4e148cb10bda5edff8255c5e824d3'
SHA = 'a835710bb135c2c687723b9474d5620f8158af90a96e07ce492f6169d7eee8cc'
PACKAGE = 'com.badlogic.gdx.math.'
HEADLESS_SHA = '0e503f992ad8d10c4ad19fe336af03b8493a8973ba7ba9048f875f638764cc1e'
NATIVES_SHA = 'f4847981d27c6524a30f5665036ec8c11f48c8eda7610bb63f742de95ffe1970'
LOADER_SHA = 'df81f23cfd6785c52d35e108eeaa3930f559d4d2770a6102e75ca7bfa6f9f27a'


def artifact(module, suffix, checksum, version=VERSION):
    cache = Path(os.getenv('XDG_CACHE_HOME', Path.home() / '.cache')) / 'ziran' / 'coverage'
    cache.mkdir(parents=True, exist_ok=True)
    jar = cache / f'{module}-{version}{suffix}.jar'
    if jar.exists():
        data = jar.read_bytes()
    else:
        url = f'https://repo.maven.apache.org/maven2/com/badlogicgames/gdx/{module}/{version}/{jar.name}'
        with urllib.request.urlopen(url, timeout=60) as response:
            data = response.read()
    if hashlib.sha256(data).hexdigest() != checksum:
        raise SystemExit(f'{jar.name} checksum mismatch')
    if not jar.exists():
        jar.write_bytes(data)
    return jar


def reference():
    return artifact('gdx', '', SHA)


def jvm_command(jar, source, *, native, headless=False):
    """Compile the exact Java client sent to ZX. Keep JNI in a separate JVM entry."""
    directory = source.parent
    libraries = [str(jar), str(artifact('gdx-jnigen-loader', '', LOADER_SHA, '2.5.2'))]
    sources = [source, *sorted((directory / 'fixture').glob('*.java'))]
    if (directory/'shader-trace.ts').is_file():
        sources.append(HERE/'ShaderTrace.java')
    if native or headless:
        sources.append(HERE / 'NativeReference.java')
    if headless:
        libraries.append(str(artifact('gdx-backend-headless', '', HEADLESS_SHA)))
        sources.append(HERE / 'HeadlessReference.java')
    lines('javac', '-cp', os.pathsep.join(libraries), '-sourcepath', directory, '-d', directory, *sources)
    command = ['java', '-cp', os.pathsep.join([str(directory), *libraries])]
    if not native:
        return [*command, 'HeadlessReference' if headless else 'Reference']
    names = {
        'Linux': {'x86_64': 'libgdx64.so', 'aarch64': 'libgdxarm64.so',
                  'armv7l': 'libgdxarm.so', 'riscv64': 'libgdxriscv64.so'},
        'Darwin': {'x86_64': 'libgdx64.dylib', 'arm64': 'libgdxarm64.dylib'},
        'Windows': {'amd64': 'gdx64.dll', 'x86': 'gdx.dll'},
    }
    name = names.get(platform.system(), {}).get(platform.machine().lower())
    if not name:
        raise RuntimeError(f'No pinned libGDX desktop JNI library for {platform.system()} {platform.machine()}')
    archive = artifact('gdx-platform', '-natives-desktop', NATIVES_SHA)
    library = directory / name
    with zipfile.ZipFile(archive) as files:
        library.write_bytes(files.read(name))
    entry = 'HeadlessReference' if headless else 'NativeReference'
    return [*command, '--enable-native-access=ALL-UNNAMED', entry, str(library.resolve())]


def vector_rectangle_cases():
    v = 'new Vector2(3,4)'
    r = 'new Rectangle(1,2,4,6)'
    for signature, expression in [
        ('<init>()', 'new Vector2().x'), ('<init>(float,float)', v + '.y'),
        ('<init>(Vector2)', f'new Vector2({v}).x'), ('len()', v + '.len()'),
        ('len2()', v + '.len2()'), ('set(float,float)', v + '.set(6,7).x'),
        ('set(Vector2)', v + '.set(new Vector2(1,2)).y'), ('cpy()', v + '.cpy().y'),
        ('add(float,float)', v + '.add(-4,5).x'), ('add(Vector2)', f'{v}.add({v}).y'),
        ('sub(float,float)', v + '.sub(2,1).y'), ('sub(Vector2)', f'{v}.sub({v}).x'),
        ('scl(float)', v + '.scl(3).y'), ('scl(float,float)', v + '.scl(2,-1).y'),
        ('scl(Vector2)', f'{v}.scl({v}).x'), ('nor()', v + '.nor().x'),
        ('nor()', 'new Vector2().nor().x'), ('dot(Vector2)', f'{v}.dot({v})'),
        ('dot(float,float)', v + '.dot(-4,3)'), ('crs(float,float)', v + '.crs(4,3)'),
        ('crs(Vector2)', f'{v}.crs({v})'), ('isZero()', v + '.isZero()'),
        ('setZero()', v + '.setZero().y'), ('dst(float,float)', v + '.dst(6,8)'),
        ('dst2(float,float)', v + '.dst2(6,8)'), ('dst(Vector2)', f'{v}.dst({v})'),
        ('dst2(Vector2)', f'{v}.dst2({v})'), ('rotateDeg(float)', v + '.rotateDeg(90).x'),
        ('rotateRad(float)', v + '.rotateRad(1).y'),
        ('lerp(Vector2,float)', v + '.lerp(new Vector2(7,8),1).y'),
        ('mulAdd(Vector2,float)', f'{v}.mulAdd({v},-2).x')]:
        yield 'Vector2', signature, expression
    for signature, expression in [
        ('<init>()', 'new Rectangle().width'), ('<init>(float,float,float,float)', r + '.height'),
        ('<init>(Rectangle)', f'new Rectangle({r}).width'), ('area()', r + '.area()'),
        ('perimeter()', r + '.perimeter()'), ('setSize(float)', r + '.setSize(3).height'),
        ('setSize(float,float)', r + '.setSize(3,9).height'),
        ('set(float,float,float,float)', r + '.set(1,3,4,5).y'),
        ('set(Rectangle)', f'new Rectangle().set({r}).height'),
        ('getCenter(Vector2)', r + '.getCenter(new Vector2()).y'),
        ('setCenter(Vector2)', f'{r}.setCenter({v}).x'), ('setCenter(float,float)', r + '.setCenter(7,8).y'),
        ('setPosition(Vector2)', f'{r}.setPosition({v}).y'), ('setPosition(float,float)', r + '.setPosition(-1,6).x'),
        ('contains(float,float)', r + '.contains(5,8)'), ('contains(float,float)', r + '.contains(0,2)'),
        ('contains(Vector2)', f'{r}.contains({v})'), ('contains(Rectangle)', f'{r}.contains({r})'),
        ('overlaps(Rectangle)', r + '.overlaps(new Rectangle(5,2,1,1))'),
        ('overlaps(Rectangle)', r + '.overlaps(new Rectangle(4,2,1,1))')]:
        yield 'Rectangle', signature, expression
    for key in ['X', 'Y', 'Width', 'Height']:
        yield 'Rectangle', f'get{key}()', f'{r}.get{key}()'
        yield 'Rectangle', f'set{key}(float)', f'{r}.set{key}(17).{key.lower()}'
    # Append to preserve the original case IDs. Probe mutation, both branches,
    # zero vectors and argument overloads, against the pinned Java implementation.
    for method in ['limit', 'limit2', 'setLength', 'setLength2']:
        for value in [0, 2, 40]:
            for component in ['x', 'y']:
                yield 'Vector2', f'{method}(float)', f'{v}.{method}({value}).{component}'
        yield 'Vector2', f'{method}(float)', f'new Vector2().{method}(2).x'
    for lo, hi in [(1, 3), (6, 8), (1, 8)]:
        for component in ['x', 'y']:
            yield 'Vector2', 'clamp(float,float)', f'{v}.clamp({lo},{hi}).{component}'
    yield 'Vector2', 'clamp(float,float)', 'new Vector2().clamp(1,2).x'
    for method in ['angle', 'angleDeg', 'angleRad']:
        for vector in [v, 'new Vector2(-3,-4)', 'new Vector2()']:
            yield 'Vector2', f'{method}()', f'{vector}.{method}()'
            yield 'Vector2', f'{method}(Vector2)', f'{vector}.{method}(new Vector2(-1,2))'
    for method in ['setAngle', 'setAngleDeg', 'setAngleRad', 'rotate']:
        for value in [-1, 0, 1]:
            for component in ['x', 'y']:
                yield 'Vector2', f'{method}(float)', f'{v}.{method}({value}).{component}'
    for method in ['rotateAround', 'rotateAroundDeg', 'rotateAroundRad']:
        for component in ['x', 'y']:
            yield 'Vector2', f'{method}(Vector2,float)', f'{v}.{method}(new Vector2(1,2),-1).{component}'
    for direction in [-1, 0, 1]:
        for component in ['x', 'y']:
            yield 'Vector2', 'rotate90(int)', f'{v}.rotate90({direction}).{component}'
    for method in ['isOnLine', 'isCollinear', 'isCollinearOpposite', 'isPerpendicular',
                   'hasSameDirection', 'hasOppositeDirection']:
        for other in ['new Vector2(6,8)', 'new Vector2(-6,-8)', 'new Vector2(-4,3)', 'new Vector2()']:
            yield 'Vector2', f'{method}(Vector2)', f'{v}.{method}({other})'
            if method not in ['hasSameDirection', 'hasOppositeDirection']:
                yield 'Vector2', f'{method}(Vector2,float)', f'{v}.{method}({other},0.1f)'
    for method in ['isZero', 'isUnit']:
        for vector in [v, 'new Vector2()', 'new Vector2(1,0)']:
            yield 'Vector2', f'{method}(float)', f'{vector}.{method}(0.1f)'
            if method == 'isUnit':
                yield 'Vector2', f'{method}()', f'{vector}.{method}()'
    for other in ['new Vector2(3,4)', 'new Vector2(3.1f,4)', 'new Vector2(8,9)']:
        yield 'Vector2', 'epsilonEquals(Vector2)', f'{v}.epsilonEquals({other})'
        yield 'Vector2', 'epsilonEquals(Vector2,float)', f'{v}.epsilonEquals({other},0.2f)'
    yield 'Vector2', 'epsilonEquals(Vector2)', 'new Vector2().epsilonEquals(null)'
    yield 'Vector2', 'epsilonEquals(Vector2,float)', 'new Vector2().epsilonEquals(null,0.2f)'
    for x in [3, 3.1, 8]:
        yield 'Vector2', 'epsilonEquals(float,float)', f'{v}.epsilonEquals({x}f,4)'
        yield 'Vector2', 'epsilonEquals(float,float,float)', f'{v}.epsilonEquals({x}f,4,0.2f)'
    for component in ['x', 'y']:
        yield 'Vector2', 'mulAdd(Vector2,Vector2)', f'{v}.mulAdd(new Vector2(2,-1),new Vector2(-3,4)).{component}'
    for method in ['getPosition', 'getSize']:
        for component in ['x', 'y']:
            yield 'Rectangle', f'{method}(Vector2)', f'{r}.{method}(new Vector2()).{component}'
    yield 'Rectangle', 'getAspectRatio()', f'{r}.getAspectRatio()'
    for method in ['fitInside', 'fitOutside', 'merge']:
        for other in ['new Rectangle(-2,-3,8,2)', 'new Rectangle(1,2,2,12)', r]:
            for component in ['x', 'y', 'width', 'height']:
                yield 'Rectangle', f'{method}(Rectangle)', f'{r}.{method}({other}).{component}'
    for component in ['x', 'y', 'width', 'height']:
        yield 'Rectangle', 'merge(Vector2)', f'{r}.merge(new Vector2(-2,12)).{component}'
        yield 'Rectangle', 'merge(float,float)', f'{r}.merge(12,-2).{component}'


def probe_blocks():
    # Keep related helpers and their calls in one class. Each class has a
    # separate JVM constant pool, limited to 65,535 entries.
    return (
        (vector_rectangle_cases, arrays_cases, vector3_cases, gl_cases, geometry_cases,
         polygon_cases, math_cases, interpolation_cases, counter_cases, distribution_cases,
         contracts_cases, collections_cases, array_extra_cases, color_cases),
        (scene_type_cases, array_selection_cases, button_cases, button_group_cases, touchpad_cases, skin_cases, slider_cases, number_utils_cases),
        (label_cases, image_button_cases, text_button_cases, list_cases, select_box_cases, text_field_cases, draw_cases, scene_tree_cases, window_cases, app_cases, tooltip_cases, gesture_cases, text_area_cases, scene_base_cases, shape_cases, batch_cases, particle_effect_cases),
        (records_cases, scene_cases, action_cases, layout_cases, asset_cases, light_cases,
         listener_cases, xml_cases, dispatch_cases, input_cases),
        (material_cases, surface_cases, bundle_cases, mesh_cases, tree_cases, instance_cases, camera_cases,
         curve_cases, http_cases, processor_cases, encoding_cases, writer_cases, control_cases, json_cases, particle_cases, widget_cases, object_array_cases),
        (bits_cases, vector_cases, vector4_cases, random_cases, array_random_cases,
         array_text_cases, rectangle_cases, collision_cases, frustum_cases, affine_cases,
         matrix_cases, matrix4_cases, quaternion_cases),
        (queue_cases, iterator_cases, ranking_cases, array_iteration_cases, set_cases,
         ordered_cases, collection_type_cases, pool_cases, pooled_list_cases, array_map_cases, sorted_list_cases, unicode_cases, container_cases),
        (scroll_cases, viewport_cases, stage_cases, profile_cases, panel_cases, selection_cases, sprite_cases, spatial_cases, heap_cases, algorithm_cases, json_parse_cases, file_cases, xml_io_cases, service_cases, data_cases, lzma_cases, identity_cases, map_view_cases, char_stream_cases, controller_cases, channel_cases, buffer_cases, model_draw_cases, pixmap_cases, frame_cases, loaded_cases, manager_cases, model_file_cases, particle_batch_cases, json_object_cases, particle_saving_cases, skin_file_cases, map_file_cases, device_cases, network_cases, reflect_cases, particle3d_cases,
         vertex_cases, intersect_cases, ray_cases, clip_cases, point_set_cases, spawn_cases, table_cases),
        (type_cases, math_type_cases, decal_cases, texture_cases, region_cases, tiled_cases, polygon_sprite_cases, nine_patch_cases, drawable_cases, shader_cases, mesh_data_cases, builder_cases, uniform_cases, font_cases, bitmap_cases, atlas_cases),
    )


def block_cases(block):
    for group in block:
        if group in (vector_rectangle_cases, vector3_cases):
            yield from group()
        else:
            yield from group.cases()


def cases():
    for block in probe_blocks():
        yield from block_cases(block)


def vector3_cases():
    v = 'new Vector3(2,3,6)'
    for signature, expression in [
        ('<init>()', 'new Vector3().z'), ('<init>(float,float,float)', v + '.y'),
        ('<init>(Vector3)', f'new Vector3({v}).z'), ('cpy()', v + '.cpy().z'),
        ('len()', v + '.len()'), ('len2()', v + '.len2()'),
        ('setZero()', v + '.setZero().z'),
        ('set(Vector3)', v + '.set(new Vector3(-1,4,2)).y'),
        ('set(float,float,float)', v + '.set(8,9,10).z'),
        ('nor()', v + '.nor().z'), ('nor()', 'new Vector3().nor().x'),
        ('lerp(Vector3,float)', v + '.lerp(new Vector3(-1,4,2),0.5f).z'),
        ('mulAdd(Vector3,float)', v + '.mulAdd(new Vector3(-1,4,2),-2).y'),
        ('mulAdd(Vector3,Vector3)', v + '.mulAdd(new Vector3(-1,4,2),new Vector3(2,-1,3)).z'),
    ]:
        yield 'Vector3', signature, expression
    for method in ['add', 'sub', 'scl']:
        for component in ['x', 'y', 'z']:
            yield 'Vector3', f'{method}(Vector3)', f'{v}.{method}(new Vector3(-1,4,2)).{component}'
            yield 'Vector3', f'{method}(float,float,float)', f'{v}.{method}(-1,4,2).{component}'
            yield 'Vector3', f'{method}(float)', f'{v}.{method}(-2).{component}'
    for method in ['dst', 'dst2', 'dot']:
        yield 'Vector3', f'{method}(Vector3)', f'{v}.{method}(new Vector3(-1,4,2))'
        yield 'Vector3', f'{method}(float,float,float)', f'{v}.{method}(-1,4,2)'
    for component in ['x', 'y', 'z']:
        yield 'Vector3', 'crs(Vector3)', f'{v}.crs(new Vector3(-1,4,2)).{component}'
        yield 'Vector3', 'crs(float,float,float)', f'{v}.crs(-1,4,2).{component}'
    for method in ['limit', 'limit2', 'setLength', 'setLength2']:
        for value in [0, 2, 60]:
            for component in ['x', 'y', 'z']:
                yield 'Vector3', f'{method}(float)', f'{v}.{method}({value}).{component}'
        yield 'Vector3', f'{method}(float)', f'new Vector3().{method}(2).x'
    for low, high in [(1,3), (8,10), (1,10)]:
        for component in ['x', 'y', 'z']:
            yield 'Vector3', 'clamp(float,float)', f'{v}.clamp({low},{high}).{component}'
    for method in ['isUnit', 'isZero']:
        for vector in [v, 'new Vector3()', 'new Vector3(1,0,0)']:
            yield 'Vector3', f'{method}()', f'{vector}.{method}()'
            yield 'Vector3', f'{method}(float)', f'{vector}.{method}(0.1f)'
    for method in ['isOnLine', 'isCollinear', 'isCollinearOpposite', 'isPerpendicular', 'hasSameDirection', 'hasOppositeDirection']:
        for other in ['new Vector3(4,6,12)', 'new Vector3(-4,-6,-12)', 'new Vector3(3,-2,0)', 'new Vector3()']:
            yield 'Vector3', f'{method}(Vector3)', f'{v}.{method}({other})'
            if method not in ['hasSameDirection', 'hasOppositeDirection']:
                yield 'Vector3', f'{method}(Vector3,float)', f'{v}.{method}({other},0.1f)'
    for other in [v, 'new Vector3(2.1f,3,6)', 'new Vector3()']:
        yield 'Vector3', 'epsilonEquals(Vector3)', f'{v}.epsilonEquals({other})'
        yield 'Vector3', 'epsilonEquals(Vector3,float)', f'{v}.epsilonEquals({other},0.2f)'
    yield 'Vector3', 'epsilonEquals(Vector3)', 'new Vector3().epsilonEquals(null)'
    for x in [2, 2.1, 8]:
        yield 'Vector3', 'epsilonEquals(float,float,float)', f'{v}.epsilonEquals({x}f,3,6)'
        yield 'Vector3', 'epsilonEquals(float,float,float,float)', f'{v}.epsilonEquals({x}f,3,6,0.2f)'


def lines(*command, timeout=300):
    if active.get() is not None:
        return active.get().run(command, check=True, timeout=timeout).stdout.splitlines()
    return subprocess.check_output(command, cwd=ROOT, text=True, timeout=timeout).splitlines()


def ts_expression(expression):
    return re.sub(r'\((?:byte|short|float|int|char)\)', '', re.sub(r'(?<=[0-9])[fL]\b', '', expression))


def build_client(source, image):
    # Compiling the aggregate Java client exceeded 15 minutes at 36,995 probes.
    # Keep the execution limit separate from the cost of compiling that source.
    lines(ROOT / 'ziran', 'build', source, '-o', image, timeout=1800)


def client_image(directory, source):
    image = directory / (source.stem + '.zx')
    build_client(source, image)
    return image


def native_results(image, count):
    native = image.with_name(image.stem + '-native')
    # Even a focused client can spend over five minutes linking the native host.
    lines(ROOT / 'ziran', 'build', image, '--target', 'native', '-o', native, timeout=1800)
    return {'native': lines(native, timeout=1800 if count > 10000 else 300)}


def browser_results(image, count):
    web = image.with_name(image.stem + '-web')
    results = {}
    timeout = 1800 if count > 10000 else 300
    lines(ROOT / 'ziran', 'build', image, '--target', 'web', '-o', web, timeout=1800)
    if image.read_bytes() != web.with_name(web.name + '-web.zx').read_bytes():
        raise RuntimeError('Browser package changed the portable image')
    # Include navigation in the browser budget and allow time for startup and shutdown.
    results['web'] = lines('node', HERE / 'browser.ts', web, str(count),
                           str((timeout - 60) * 1000), str(network_cases.WEB), timeout=timeout)
    # A web build picks the C/Wasm engine for an image with built-ins that the
    # JavaScript runtime lacks. The browser run has then covered its only engine.
    if not web.with_name(web.name + '.wasm').is_file():
        results['portable'] = lines('node', HERE.parent / 'portable.ts', image, timeout=timeout)
    return results


def target_results(image, count):
    return browser_results(image, count) | native_results(image, count)


def compare_stage(run, name, probes, expected, values):
    """Keep diagnostics after interruption. Only final scoring grants credit."""
    if len(values) != len(probes) or len(expected) != len(probes):
        raise RuntimeError(f'Incomplete {name} results: {len(values)} vs {len(expected)} reference for {len(probes)} probes')
    failures = []
    for (owner, method, expr), ref, got in zip(probes, expected, values, strict=True):
        if not probe_equal(owner, got, ref, method):
            failures.append((owner, method, expr, ref, got))
    run.record('comparison', [name], key(values), count=len(probes), mismatches=len(failures), examples=failures[:20])


def frontend_checks(directory, targets, lua_reference=None):
    """Language controls add no API inventory rows and must match the JDK."""
    lua = HERE / 'LuaBytes.lua'
    lua_reference = shutil.which(str(lua_reference or 'luajit'))
    if lua_reference is None:
        raise RuntimeError('LuaJIT reference required; set --lua-reference to its executable')
    lua_version = active.get().run([lua_reference, '-v'], stderr=subprocess.STDOUT, check=True, timeout=30).stdout.strip()
    if not lua_version.startswith('LuaJIT 2.1.'):
        raise RuntimeError(f'Expected LuaJIT 2.1 reference, received {lua_version!r}')
    with open(lua_reference, 'rb') as executable:
        lua_sha = hashlib.file_digest(executable, 'sha256').hexdigest()
    lua_expected = lines(lua_reference, lua)
    if lines(ROOT / 'ziran', 'run', lua) != lua_expected:
        raise RuntimeError('Lua byte/nil control differs from LuaJIT')
    cycle = HERE / 'frontend_cycle.ts'
    cycle_image = client_image(directory, cycle)
    if lines(ROOT / 'ziran', 'run', cycle_image) != ['á😀']:
        raise RuntimeError('Recursive public union control differs')
    invalid = active.get().run([ROOT / 'ziran', 'check', HERE / 'frontend_cycle_invalid.ts'], stderr=subprocess.PIPE, timeout=300)
    if invalid.returncode == 0 or 'TS2456' not in invalid.stderr:
        raise RuntimeError('Unguarded private recursive alias was not rejected')
    if targets:
        for name, values in target_results(cycle_image, 1).items():
            if values != ['á😀']:
                raise RuntimeError(f'Recursive public union control differs on {name}')
    source = HERE / 'JavaText.java'
    expected = lines('java', source)
    image = client_image(directory, source)
    measured = {'Java on ZX': lines(ROOT / 'ziran', 'run', image)}
    if targets:
        measured.update(target_results(image, len(expected)))
    for name, values in measured.items():
        if values != expected:
            raise RuntimeError(f'Java frontend control differs on {name}: {values!r} != {expected!r}')
    return dict(cases=len(expected), targets=list(measured), lua_bytes=True,
                lua_reference=dict(version=lua_version, sha256=lua_sha), passed=True)


def equal(actual, expected):
    if actual == expected:
        return True
    try:
        return math.isclose(float(actual), float(expected), rel_tol=1e-6, abs_tol=1e-6)
    except ValueError:
        return False


def probe_equal(owner, actual, expected, method=''):
    if actual == expected:
        return True
    # Text such as "0042" or "1.2500" is an observable part of the data.
    if owner == 'com.badlogic.gdx.utils.CharArray' and method.startswith((
            'append(int,int', 'append(long,int', 'appendAll(', 'appendWithSeparators(')):
        return False
    if owner == json_cases.OWNER and method.startswith((
            'asString', 'getString(', 'toJson(', '<init>(', 'set(')):
        return False
    if owner == xml_cases.OWNER and method.startswith((
            'get(', 'getAttribute(', 'getText()', 'getName()', 'getChildByName')):
        return False
    # Even one low bit of a large integer hash matters.
    if owner == unicode_cases.OWNER and method.startswith(('codePoint', 'offsetByCodePoints')):
        return actual == expected
    exact_random = (owner == random_cases.R and method not in ('nextDouble()', 'nextFloat()', 'nextBoolean()', '<init>()')) or (
        owner == random_cases.M and method == 'random')
    if method in ('toString()', 'toString(java.lang.String)', 'quoteName(java.lang.String)', 'quoteValue(java.lang.Object)'):
        return False
    exact_long = owner.partition('$')[0] in ('com.badlogic.gdx.utils.LongArray', queue_cases.LONG,
        'com.badlogic.gdx.utils.LongMap', 'com.badlogic.gdx.utils.ObjectLongMap', set_cases.LONG) or method == 'clamp(long,long,long)'
    # println includes a decimal point for finite floats, even for 1.0f.
    # Helpers can observe an integer on a method that returns a different type.
    integer_result = re.fullmatch(r'-?[0-9]+', expected) is not None
    if integer_result or owner == bits_cases.OWNER or method == 'hashCode()' or exact_random or exact_long:
        try:
            # Existing numeric helpers can print the same int in exponent notation.
            return Decimal(actual) == Decimal(expected)
        except InvalidOperation:
            return False
    return equal(actual, expected)


REPLAY_GAME = ROOT / 'examples/gdx/Catch.java'
REPLAY_FIELDS = ('score', 'missed', 'player.x', 'drop.x', 'drop.y', 'velocity.y')
REPLAY_TICKS = 540
REPLAY_CHECKPOINTS = REPLAY_TICKS // 10


def replay_sources(directory, jar):
    """Share the playable example and its exact pointer trace with the benchmark."""
    # Move under the first few drops, then deliberately miss until game over.
    trace = [160, 160, 160, 160, 160, 160, 160, 160, 160, 196, 196, 196,
             196, 196, 196, 196, 196, 196, -20, 360, 32, 320, 140, 285]
    staged = directory / 'examples/gdx/Catch.java'
    staged.parent.mkdir(parents=True)
    staged.write_bytes(REPLAY_GAME.read_bytes())
    runner = directory / 'Replay.java'
    client = directory / 'replay.ts'
    def loop(index, output):
        moves = ''.join(f'if (i == {i * 10}) game.move({x});\n' for i, x in enumerate(trace))
        lines = ''.join(f'{output}(game.{field});\n' for field in REPLAY_FIELDS)
        return (f'for ({index} i = 0; i < {REPLAY_TICKS}; i++) {{\n{moves}game.tick();\n'
                f'if (i % 10 == 9) {{\n{lines}}}\n}}\n')
    runner.write_text('import examples.gdx.Catch;\npublic class Replay {\n'
                      + 'public static void main(String[] args) {\nCatch game = new Catch();\n'
                      + loop('int', 'System.out.println') + '}\n}\n')
    client.write_text('import { print } from "ziran";\n'
                      + f'import {{ Catch }} from "{REPLAY_GAME}";\n'
                      + 'export function main() { const game = new Catch();\n'
                      + loop('let', 'print') + '}\n')
    lines('javac', '-cp', jar, '-d', directory, runner, staged)
    return runner, client, ['java', '-cp', os.pathsep.join([str(directory), str(jar)]), 'Replay']


def replay_result(expected, results):
    fields = REPLAY_FIELDS
    if len(expected) != REPLAY_CHECKPOINTS * len(fields):
        raise ValueError('Incomplete libGDX reference replay')
    mismatches = []
    for language, values in results.items():
        for index, (want, got) in enumerate(zip(expected, values, strict=True)):
            if not probe_equal('examples.gdx.Catch', got, want):
                mismatches.append(dict(client=language, tick=(index // len(fields) + 1) * 10,
                                       field=fields[index % len(fields)], expected=want, actual=got))
    final = dict(zip(fields, expected[-len(fields):], strict=True))
    if int(final['score']) < 1 or int(final['missed']) != 3:
        raise ValueError(f'Replay must cover a catch and game over: {final}')
    return dict(ticks=REPLAY_TICKS, checkpoints=REPLAY_CHECKPOINTS, final=final, mismatches=mismatches)


def replay(directory, jar):
    runner, client, command = replay_sources(directory, jar)
    zx = ROOT / 'ziran'
    return replay_result(lines(*command), {'java': lines(zx, 'run', runner), 'typescript': lines(zx, 'run', client)})


def suite_data(api, game):
    """Expose the same reference run to the aggregate coverage reporter."""
    source = dict(name='libGDX core', version=VERSION, sha256=SHA, license='Apache-2.0',
                  url=f'https://github.com/libgdx/libgdx/releases/tag/{VERSION}')
    features = []
    results = []
    for key, item in api.items():
        owner = key.split('#')[0].split('$')[0]
        url = f'https://github.com/libgdx/libgdx/blob/{VERSION}/gdx/src/{owner.replace(".", "/")}.java'
        features.append(dict(id=key, name=item['signature'], category=item['kind'], url=url))
        for n, case in enumerate(item.get('cases', []), 1):
            measured = {'Java on ZX': case['java'], 'TypeScript on ZX': case['typescript']}
            measured.update(case.get('targets', {}))
            backends = {client: 'pass' if probe_equal(owner, value, case['expected'], key.partition('#')[2]) else 'fail'
                        for client, value in measured.items()}
            results.append(dict(id=f'{key}/{n}', feature=key, backends=backends,
                                status='pass' if case['passed'] else 'fail',
                                detail=f"{case['expression']} → upstream {case['expected']}, "
                                       f"Java {case['java']}, TypeScript {case['typescript']}"))
    return dict(inventory={'$schema': '../inventory.schema.json', 'suite': 'libgdx',
                           'sources': [source], 'features': features, 'excluded': []},
                results=results, replay=game)


def client_helpers(language, groups):
    for group in groups:
        if group in (vector_rectangle_cases, vector3_cases, gl_cases, math_cases):
            continue
        source = group.helpers(language)
        yield source if isinstance(source, str) else ''.join(source)


def java_probe_methods(helpers, expressions):
    """Group single-line Object probes without sharing any per-call state."""
    # Tens of thousands of separate methods make Java name resolution expensive.
    # Each switch arm retains the original body, return type and local scope.
    # Keep other helpers (including typed overloads) intact.
    calls = {}
    source = []
    used = set(expressions)
    pattern = re.compile(r'static Object (\w+\(\)) *\{(.*)\}')
    arms = []
    for line in helpers.split('\n'):
        match = pattern.fullmatch(line)
        if not match or match[1] not in used:
            source.append(line)
            continue
        expr, body = match.groups()
        if expr in calls:
            raise ValueError(f'Duplicate Java helper {expr}')
        method, slot = divmod(len(arms), 16)
        calls[expr] = f'observe{method}({slot})'
        arms.append(f'case {slot}: {{{body}}} // {expr}')
    for index in range(0, len(arms), 16):
        source.append(f'static Object observe{index // 16}(int probeId) {{')
        source.append('switch (probeId) {')
        source.extend(arms[index:index + 16])
        source.append('default: throw new IllegalArgumentException();')
        source.append('}}')
    return '\n'.join(source) + '\n', [calls.get(expr, expr) for expr in expressions]


def client_sources(directory, probes):
    device_source = device_cases.java_source()
    upstream = Path(directory) / 'Reference.java'
    client = Path(directory) / 'client.ts'
    classes = {
        'math.collision': (*collision_cases.CLASSES, 'OrientedBoundingBox'),
        'math': ('Polygon', 'Polyline', 'GeometryUtils', 'Frustum', 'Plane', 'Affine2', 'Matrix3', 'Matrix4', 'Quaternion', 'WindowedMean', 'CumulativeDistribution', 'FloatCounter', 'MathUtils', 'RandomXS128',
                 'Circle', 'Ellipse', 'GridPoint2', 'GridPoint3', 'Vector2', 'Vector3', 'Vector4', 'Rectangle'),
        'scenes.scene2d': scene_cases.CLASSES,
        'scenes.scene2d.ui': ('Value', 'Value.Fixed', 'Table', 'ScrollPane', 'Widget', 'WidgetGroup', 'Container', 'HorizontalGroup', 'VerticalGroup'),
        'scenes.scene2d.actions': (*action_cases.CLASSES, 'Actions'),
        'graphics.g2d': ('PolygonRegion', 'PolygonSprite'),
        'graphics': ('Color', 'GL20', 'GL30', 'GL31', 'GL32'),
        'utils': ('JsonValue', 'Scaling', 'ArrayMap', 'ArrayMap.Entries', 'ArrayMap.Values', 'PooledLinkedList', 'OrderedSet', 'OrderedMap', 'OrderedSet.OrderedSetIterator', 'OrderedMap.OrderedMapKeys',
                  'OrderedMap.OrderedMapEntries', 'OrderedMap.OrderedMapValues', 'ObjectSet', 'ObjectSet.ObjectSetIterator', 'IntSet', 'IntSet.IntSetIterator', 'LongSet', 'LongSet.LongSetIterator', 'SnapshotArray', 'DelayedRemovalArray', 'LongMap', 'ObjectLongMap', 'LongQueue', 'SortedIntList', 'Bits', 'Sort', 'Select', 'QuickSelect', 'Collections', 'Array.ArrayIterator', 'Array.ArrayIterable', 'Queue', 'Queue.QueueIterator', 'Queue.QueueIterable', 'ObjectMap',
                  'ObjectIntMap', 'ObjectFloatMap', 'IntMap', 'IntIntMap', 'IntFloatMap', 'Array',
                  'CharArray', 'BooleanArray', 'IntArray', 'LongArray', 'FloatArray', 'ByteArray', 'ShortArray'),
    }
    imports = ''.join(f'import com.badlogic.gdx.{package}.{name};\n'
                      for package, names in classes.items() for name in names)
    imports += ''.join(f'import {name};\n' for name, entry in asset_cases.IMPORTS if entry == 'records.c')
    imports += ''.join(f'import {name};\n' for name, entry in light_cases.IMPORTS if entry == 'vector3.c' and name != light_cases.VECTOR)
    imports += ''.join(f'import {name};\n' for name, entry in particle_cases.IMPORTS if entry == 'records.c')
    imports += ''.join(f'import {name.replace("$", ".")};\n' for name in listener_cases.OWNERS)
    imports += ''.join(f'import {name};\n' for name, _ in xml_cases.IMPORTS)
    imports += ''.join(f'import {name};\n' for name in (dispatch_cases.VECTOR, dispatch_cases.LAYOUT, dispatch_cases.DRAWABLE))
    imports += ''.join(f'import {name};\n' for name, entry in input_cases.IMPORTS if entry == 'records.c')
    imports += ''.join(f'import {name};\n' for name, entry in material_cases.IMPORTS if entry == 'records.c')
    imports += ''.join(f'import {name};\n' for name, entry in surface_cases.IMPORTS if entry in ('records.c', 'game.c'))
    imports += ''.join(f'import {name};\n' for name in (bundle_cases.SET, bundle_cases.MAT, bundle_cases.ENV, bundle_cases.BASE))
    imports += ''.join(f'import {name};\n' for name, entry in mesh_cases.IMPORTS if entry == 'records.c' and name not in (bundle_cases.MAT, bundle_cases.ENV))
    imports += ''.join(f'import {name};\n' for name in (tree_cases.NODE, tree_cases.MODEL, tree_cases.DISP))
    imports += f'import {instance_cases.OWNER};\n'
    imports += ''.join(f'import {name};\n' for name in (camera_cases.OWNER, camera_cases.ORTHO, camera_cases.PERSP))
    imports += ''.join(f'import {name};\n' for name, _ in curve_cases.IMPORTS if name.split('.')[-1] in ['Bezier', 'CatmullRomSpline', 'BSpline', 'Path'])
    imports += ''.join(f'import {name};\n' for name, _ in http_cases.IMPORTS if name.split('.')[-1] in ['HttpRequest', 'HttpRequestBuilder'])
    imports += ''.join(f'import {name};\n' for name, _ in processor_cases.IMPORTS if name.split('.')[-1] in ['InputProcessor', 'InputAdapter', 'InputMultiplexer', 'InputEventQueue'])
    imports += ''.join(f'import {name};\n' for name, _ in encoding_cases.IMPORTS if name.split('.')[-1] in ['Base64Coder', 'CharMap'])
    imports += ''.join(f'import {name};\n' for name, _ in writer_cases.IMPORTS if name.split('.')[-1] in ['JsonWriter', 'JsonString'])
    imports += ''.join(f'import {name};\n' for name, _ in control_cases.IMPORTS if name.split('.')[-1] in ['Stack', 'ProgressBar'])
    imports += ''.join(f'import {name};\n' for name, _ in profile_cases.IMPORTS if name not in {profile_cases.G+f'GL{n}' for n in profile_cases.LEVELS})
    spawn_java, spawn_ts = spawn_cases.imports(directory)
    imports += spawn_java
    imports += profile_cases.java_import(Path(directory))
    imports += f'import {type_cases.REFLECT};\n'
    imports += ''.join(f'import {drawable_cases.UTIL}{name};\n' for name in (*drawable_cases.TYPES, 'TransformDrawable', 'TiledDrawable'))
    imports += ''.join(f'import {name};\n' for name, _ in font_cases.IMPORTS[:3] + bitmap_cases.IMPORTS[:3] + atlas_cases.IMPORTS[:4])
    imports += f'import {mesh_data_cases.MESH};\n'
    imports += f'import {builder_cases.INTERFACE};\n'
    imports += ''.join(f'import {name};\n' for name,_ in uniform_cases.IMPORTS[:3])
    imports += ''.join(f'import {builder_cases.SHAPE_PACKAGE}{name};\n' for name in builder_cases.SHAPES)
    shader_java, shader_ts = shader_cases.imports(directory)
    imports += shader_java
    imports += ''.join(f'import {name};\n' for name in tiled_cases.NEW_TYPES)
    texture_java, texture_ts = texture_cases.imports(directory)
    imports += texture_java + ''.join(f'import {name};\n' for name in texture_cases.GAME if name != surface_cases.TEX)
    view_java, view_ts = viewport_cases.imports(directory)
    imports += view_java + ''.join(f'import {name};\n' for name in viewport_cases.GAME)
    keys_java, keys_ts = array_selection_cases.imports(directory)
    field_java, field_ts = text_field_cases.imports(Path(directory))
    nodes_java, nodes_ts = scene_tree_cases.imports(directory)
    dialog_java, dialog_ts = window_cases.imports(directory)
    app_java, app_ts = app_cases.imports(directory)
    touch_java, touch_ts = gesture_cases.imports(directory)
    edit_java, edit_ts = text_area_cases.imports(directory)
    base_java, base_ts = scene_base_cases.imports(directory)
    lines_java, lines_ts = shape_cases.imports(directory)
    batch_java, batch_ts = batch_cases.imports(directory)
    effect_java, effect_ts = particle_effect_cases.imports(directory)
    supply_java, supply_ts = container_cases.imports(directory)
    tool_java, tool_ts = algorithm_cases.imports(directory)
    file_java, file_ts = file_cases.imports(directory)
    xml_java, xml_ts = xml_io_cases.imports(directory)
    service_java, service_ts = service_cases.imports(directory)
    data_java, data_ts = data_cases.imports(directory)
    lzma_java, lzma_ts = lzma_cases.imports(directory)
    identity_java, identity_ts = identity_cases.imports(directory)
    mapview_java, mapview_ts = map_view_cases.imports(directory)
    chars_java, chars_ts = char_stream_cases.imports(directory)
    control3d_java, control3d_ts = controller_cases.imports(directory)
    channel_java, channel_ts = channel_cases.imports(directory)
    particle3d_java, particle3d_ts = particle3d_cases.imports(directory)
    buffer_java, buffer_ts = buffer_cases.imports(directory)
    draw3d_java, draw3d_ts = model_draw_cases.imports(directory)
    pixmap_java, pixmap_ts = pixmap_cases.imports(directory)
    frame_java, frame_ts = frame_cases.imports(directory)
    loaded_java, loaded_ts = loaded_cases.imports(directory)
    manager_java, manager_ts = manager_cases.imports(directory)
    model_file_java, model_file_ts = model_file_cases.imports(directory)
    speck_java, speck_ts = particle_batch_cases.imports(directory)
    object_java, object_ts = json_object_cases.imports(directory)
    saving_java, saving_ts = particle_saving_cases.imports(directory)
    skin_java, skin_ts = skin_file_cases.imports(directory)
    maps_java, maps_ts = map_file_cases.imports(directory)
    device_java, device_ts = device_cases.imports(directory, device_source)
    net_java, net_ts = network_cases.imports(directory)
    reflect_java, reflect_ts = reflect_cases.imports(directory)
    parse_java, parse_ts = json_parse_cases.imports(directory)
    task_java, task_ts = action_cases.task_imports(Path(directory))
    imports += keys_java + field_java + nodes_java + dialog_java + app_java + touch_java + edit_java + base_java + lines_java + batch_java + effect_java + supply_java + tool_java + parse_java + file_java + xml_java + service_java + data_java + lzma_java + identity_java + mapview_java + chars_java + control3d_java + channel_java + particle3d_java + buffer_java + draw3d_java + pixmap_java + frame_java + loaded_java + manager_java + model_file_java + speck_java + object_java + saving_java + skin_java + maps_java + device_java + net_java + reflect_java + task_java + f"import {button_cases.OWNER};\nimport {image_button_cases.OWNER};\nimport {list_cases.OWNER};\nimport {select_box_cases.OWNER};\nimport {select_box_cases.OWNER}.SelectBoxScrollPane;\nimport {text_button_cases.UI}TextButton;\nimport {text_button_cases.UI}ImageTextButton;\nimport {text_button_cases.UI}CheckBox;\nimport {button_group_cases.GROUP};\nimport {touchpad_cases.OWNER};\nimport {stage_cases.STAGE};\nimport {skin_cases.OWNER};\nimport {slider_cases.OWNER};\nimport {label_cases.OWNER};\nimport {number_utils_cases.OWNER};\n"
    imports += selection_cases.java_import(Path(directory))
    imports += ''.join(f'import {name};\n' for name, _ in tooltip_cases.IMPORTS)
    imports += heap_cases.java_import(Path(directory))
    imports += ''.join(f'import {name};\n' for name, _ in panel_cases.IMPORTS if name.split('.')[-1] in ['Image', 'SplitPane'])
    imports += ''.join(f'import {name};\n' for name, _ in selection_cases.IMPORTS if name.split('.')[-1] in ['Selection'])
    imports += ''.join(f'import {name};\n' for name, _ in sprite_cases.IMPORTS if name.split('.')[-1] in ['Sprite'])
    imports += ''.join(f'import {name};\n' for name, _ in heap_cases.IMPORTS if name.split('.')[-1] in ['BinaryHeap'])
    imports += ''.join(f'import {name};\n' for name,_ in clip_cases.IMPORTS[:2])
    imports += f'import {vertex_cases.OWNER};\nimport {intersect_cases.OWNER};\n'
    imports += ''.join(f'import {name};\n' for name,_ in pool_cases.IMPORTS[:len(pool_cases.TYPES)])
    imports += ''.join(f'import {name};\n' for name,_ in point_set_cases.IMPORTS[:3])
    blocks = probe_blocks()
    with upstream.open('w') as java:
        java.write(imports + array_map_cases.java_import(Path(directory)) + layout_cases.java_import(Path(directory))
                   + sorted_list_cases.java_import(Path(directory))
                   + interpolation_cases.java_imports() + contracts_cases.java_imports()
                   + records_cases.java_imports() + 'class Reference {\n')
        java.write('public static void main(String[] args) {\n')
        java.writelines(f'ProbeBlock{i}.run();\n' for i in range(len(blocks)))
        java.write('}\n}\n')
        offset = 0
        for i, block in enumerate(blocks):
            expressions = [expr for _, _, expr in block_cases(block)]
            end = offset + len(expressions)
            if expressions != [expr for _, _, expr in probes[offset:end]]:
                raise ValueError(f'Java probe order changed in block {i}')
            offset = end
            java.write(f'class ProbeBlock{i} {{\n')
            helpers, expressions = java_probe_methods(''.join(client_helpers('java', block)), expressions)
            java.write(helpers)
            # Bound each method's bytecode as well as the class constant pool.
            batches = range(0, len(expressions), 200)
            java.write('static void run() {\n')
            java.writelines(f'probeBatch{j}();\n' for j in batches)
            java.write('}\n')
            for j in batches:
                java.write(f'static void probeBatch{j}() {{\n')
                java.writelines(f'System.out.println({expr});\n' for expr in expressions[j:j + 200])
                java.write('}\n')
            java.write('}\n')
        if offset != len(probes):
            raise ValueError('Extra probes after the final Java block')
    client.write_text('import {print} from "ziran";\n'
                      + f'import {{Vector2, Rectangle, Polygon, Polyline, GeometryUtils, Scaling}} from "{ROOT}/modules/gdx/gdx.c";\n'
                      + f'import {{Vector3, Vector4, Frustum, Plane, OrientedBoundingBox, {", ".join(collision_cases.CLASSES)}}} from "{ROOT}/modules/gdx/vector3.c";\n'
                      + f'import {{IntArray, LongArray, FloatArray, ByteArray, ShortArray, CharArray, BooleanArray}} from "{ROOT}/modules/gdx/arrays.c";\n'
                      + f'import {{GL20, GL30, GL31, GL32}} from "{ROOT}/modules/gdx/gl.c";\n'
                      + f'import {{Bresenham2, ConvexHull, EarClippingTriangulator, Circle, Ellipse, GridPoint2, GridPoint3}} from "{ROOT}/modules/gdx/geometry.c";\n'
                      + f'import {{Affine2, Matrix3, Matrix4, Quaternion, MathUtils, RandomXS128, WindowedMean, CumulativeDistribution, FloatCounter, {interpolation_cases.exports()}}} from "{ROOT}/modules/gdx/math.c";\n'
                      + f'import {{ {contracts_cases.exports().replace("ModelTexture, ", "").replace("G3dModelLoader, ", "").replace("MeshBuilder, ", "")} }} from "{ROOT}/modules/gdx/contracts.c";\n'
                      + f'import {{Pool, Poolable, PoolSupplier, DefaultPool, ReflectionPool, PoolManager, ArrayMap, Keys as ArrayMapKeys, Entries, Values, PooledLinkedList, OrderedSet, OrderedSetIterator, OrderedMap, OrderedMapKeys, OrderedMapValues, OrderedMapEntries, ObjectSet, ObjectSetIterator, IntSet, IntSetIterator, LongSet, LongSetIterator, SnapshotArray, DelayedRemovalArray, LongMap, ObjectLongMap, LongQueue, SortedIntList, Node as SortedListNode, Bits, Sort, Select, QuickSelect, Collections, ArrayIterator, ArrayIterable, Queue, QueueIterator, QueueIterable, ObjectMap, ObjectIntMap, ObjectFloatMap, IntMap, IntIntMap, IntFloatMap, Array as GdxArray}} from "{ROOT}/modules/gdx/collections.c";\n'
                      + f'import {{ Color, NumberUtils }} from "{ROOT}/modules/gdx/color.c";\n'
                      + f'import {{ JsonValue, {records_cases.exports()} }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ Actor, Group, Stage, Skin, UIUtils, Event, InputEvent, FocusEvent, Type, {", ".join(listener_cases.CLASSES)}, Value, Fixed, Cell as LayoutCell, Table, Button, ImageButton, TextButton, ImageTextButton, CheckBox, ButtonGroup, Touchpad, ScrollPane, Widget, WidgetGroup, Container, HorizontalGroup, VerticalGroup, {", ".join(action_cases.CLASSES)}, Actions }} from "{ROOT}/modules/gdx/scene.c";\n'
                      + f'import {{ {", ".join(asset_cases.OWNERS)} }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ {", ".join(light_cases.CLASSES)} }} from "{ROOT}/modules/gdx/vector3.c";\n'
                      + f'import {{ {", ".join(particle_cases.CLASSES)} }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ Element }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ Vector }} from "{ROOT}/modules/gdx/gdx.c";\n'
                      + f'import {{ Drawable, TransformDrawable, SpriteDrawable, TextureRegionDrawable, NinePatchDrawable, TiledDrawable }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ Layout }} from "{ROOT}/modules/gdx/scene.c";\n'
                      + f'import {{ NativeInputConfiguration, TextInputWrapper, InputStringValidator, NativeInputCloseCallback }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ Attribute, ColorAttribute, FloatAttribute, IntAttribute, BlendingAttribute, DepthTestAttribute }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ TextureDescriptor, DirectionalLightsAttribute, PointLightsAttribute, SpotLightsAttribute, TextureAttribute, CubemapAttribute }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ Attributes, Material, Environment, BaseLight }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ Inputs, Uniform, Validator, PatchShapeBuilder, BoxShapeBuilder, SphereShapeBuilder, EllipseShapeBuilder, CylinderShapeBuilder, ConeShapeBuilder, CapsuleShapeBuilder, ArrowShapeBuilder, MeshBuilder, MeshPartBuilder, MeshPart, NodeAnimation, NodeKeyframe, Animation, NodePart, Renderable, VertexInfo }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ Node, Model, Disposable }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ ModelInstance }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ Camera, OrthographicCamera, PerspectiveCamera }} from "{ROOT}/modules/gdx/vector3.c";\n'
                      + f'import {{ Bezier, CatmullRomSpline, BSpline, Path }} from "{ROOT}/modules/gdx/geometry.c";\n'
                      + f'import {{ HttpRequest, HttpRequestBuilder }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ InputProcessor, InputAdapter, InputMultiplexer, InputEventQueue }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ Base64Coder, CharMap }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ JsonWriter, JsonString }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ Stack, ProgressBar, Slider, Label }} from "{ROOT}/modules/gdx/scene.c";\n'
                      + f'import {{ Gdx, Graphics, Timer, Task, ApplicationAdapter, GestureDetector, GestureAdapter, GestureListener }} from "{ROOT}/modules/gdx/game.c";\n'
                      + f'import {{ GL20Interceptor, GL30Interceptor, GL31Interceptor, GL32Interceptor, GLInterceptor, GLProfiler, GLErrorListener, GL32Calls }} from "{ROOT}/modules/gdx/gl.c";\n'
                      + f'import {{ Image, SplitPane }} from "{ROOT}/modules/gdx/scene.c";\n'
                      + f'import {{ Selection, ArraySelection, List, SelectBox, SelectBoxScrollPane, TextField, Tree, Window, Dialog, Tooltip, TooltipManager, TextTooltip, DragAndDrop, DragScrollListener, ActorGestureListener, Source, Target, TextArea, TextAreaListener, TextFieldClickListener, NativeOnscreenKeyboard, OnscreenKeyboard, DefaultOnscreenKeyboard, DigitsOnlyFilter }} from "{ROOT}/modules/gdx/scene.c";\n'
                      + f'import {{ Sprite, PolygonRegion, PolygonSprite, TextureAtlas, TextureAtlasData, AtlasRegion, AtlasSprite }} from "{ROOT}/modules/gdx/contracts.c";\n'
                      + f'import {{ BinaryHeap, Node as HeapNode }} from "{ROOT}/modules/gdx/arrays.c";\n'
                      + f'import {{ GlyphRun, GlyphLayout, BitmapFontData, BitmapFont, BitmapFontCache, Colors, Mesh, VertexAttributes }} from "{ROOT}/modules/gdx/records.c";\n'
                      + f'import {{ Intersector, MinimumTranslationVector, SplitTriangle }} from "{ROOT}/modules/gdx/geometry.c";\n'
                      + f'import {{ClassReflection}} from "{ROOT}/modules/gdx/contracts.c";\n'
                      + f'import {{ TiledMapImageLayer, TiledMapTileMapObject, TiledMapTile }} from "{ROOT}/modules/gdx/contracts.c";\n'
                      + keys_ts + field_ts + nodes_ts + dialog_ts + app_ts + touch_ts + edit_ts + base_ts + lines_ts + batch_ts + effect_ts + supply_ts + tool_ts + parse_ts + file_ts + xml_ts + service_ts + data_ts + lzma_ts + identity_ts + mapview_ts + chars_ts + control3d_ts + channel_ts + particle3d_ts + buffer_ts + draw3d_ts + pixmap_ts + frame_ts + loaded_ts + manager_ts + model_file_ts + speck_ts + object_ts + saving_ts + skin_ts + maps_ts + device_ts + net_ts + reflect_ts + task_ts + spawn_ts + view_ts + texture_ts + shader_ts
                      + f'import {{ {", ".join(name.split(".")[-1] for name in viewport_cases.GAME + texture_cases.GAME)} }} from "{ROOT}/modules/gdx/game.c";\n'
                      + ''.join(source for block in blocks for source in client_helpers('typescript', block))
                      + 'export function main() {\n' + ''.join(f'print({ts_expression(expr)});\n' for _, _, expr in probes) + '}\n')
    return upstream, client


def additional_inputs():
    """Actual web/byte dependencies omitted by the historical site capture."""
    paths = {HERE.parent / 'portable.ts', ROOT / 'tools/native-env', ROOT / 'modules/text/ziran_text.h'}
    paths.update(ROOT / 'modules/process' / name for name in (
        'platform-host.h', 'process.c', 'windows.c', 'inspection.c', 'native.json'))
    for directory in ['src/platform/web', 'tools/web', 'modules/bytes']:
        paths.update(path for path in (ROOT / directory).rglob('*')
                     if path.is_file() and not any(part in {'.git', 'build', 'node_modules', '__pycache__'}
                                                   for part in path.relative_to(ROOT).parts))
    result = {}
    for path in sorted(paths):
        with path.open('rb') as source:
            result[str(path.relative_to(ROOT))] = hashlib.file_digest(source, 'sha256').hexdigest()
    return result


def core_inventory(rows):
    api = {}
    packages = defaultdict(Counter)
    for line in sorted(rows):
        package, kind, signature = line.split('\t')
        key = signature.partition(':')[0]
        if key in api:
            raise ValueError(f'Duplicate libGDX core inventory ID {key}')
        packages[package][kind] += 1
        api[key] = dict(kind=kind, signature=signature, status='untested')
    if len(api) != CORE_IDS:
        raise ValueError(f'libGDX {VERSION} inventory has {len(api)} IDs, expected {CORE_IDS}')
    if hashlib.sha256('\n'.join(sorted(api)).encode('utf-8')).hexdigest() != CORE_ID_SHA:
        raise ValueError(f'libGDX {VERSION} inventory IDs changed')
    return api, packages


def probe_key(owner, method):
    return owner if method == type_cases.TYPE else owner + '#' + method


def inventory_probes(api):
    """Resolve each executable probe to a pinned public member before building."""
    type_checks = {(owner, expr) for owner, method, expr in type_cases.cases() if method == type_cases.TYPE}
    for group in (scene_type_cases, array_selection_cases, button_group_cases, stage_cases, skin_cases, slider_cases, label_cases, image_button_cases, text_button_cases, list_cases, select_box_cases, text_field_cases, draw_cases, scene_tree_cases, window_cases, app_cases, tooltip_cases, gesture_cases, text_area_cases, scene_base_cases, shape_cases, batch_cases, particle_effect_cases, number_utils_cases, collection_type_cases, container_cases, algorithm_cases, json_parse_cases, file_cases, xml_io_cases, service_cases, data_cases, lzma_cases, identity_cases, map_view_cases, math_type_cases, clip_cases, pool_cases, point_set_cases, tiled_cases, texture_cases, polygon_sprite_cases, nine_patch_cases, drawable_cases, shader_cases, mesh_data_cases, builder_cases, uniform_cases, font_cases, bitmap_cases, atlas_cases, controller_cases, channel_cases, particle3d_cases, buffer_cases, model_draw_cases, pixmap_cases, frame_cases, loaded_cases, manager_cases, model_file_cases, particle_batch_cases, json_object_cases, particle_saving_cases, skin_file_cases, map_file_cases, device_cases, network_cases, reflect_cases):
        type_checks.update((owner, expr) for owner, _, expr in group.type_checks())
    for name, method, expr in cases():
        owner = name if '.' in name else PACKAGE + name
        for param in ['IntArray', 'LongArray', 'FloatArray', 'ByteArray', 'ShortArray', 'CharArray', 'BooleanArray']:
            method = re.sub(r'(?<![\w.$])' + param + r'\b', 'com.badlogic.gdx.utils.' + param, method)
        for param in ['Rectangle', 'Vector2', 'Vector3', 'Circle', 'Ellipse', 'GridPoint2', 'GridPoint3']:
            method = re.sub(r'(?<![\w.$])' + param + r'\b', PACKAGE + param, method)
        key = probe_key(owner, method)
        if key not in api:
            raise ValueError(f'Unknown libGDX probe ID {key}')
        if method == type_cases.TYPE:
            if api[key]['kind'] not in ('type', 'nested') or (owner, expr) not in type_checks:
                raise ValueError(f'Untested libGDX type {key}')
        yield owner, method, expr


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--json', action='store_true')
    parser.add_argument('--suite', action='store_true', help=argparse.SUPPRESS)
    parser.add_argument('--require-complete', action='store_true')
    parser.add_argument('--lua-reference', type=Path, default=os.getenv('ZIRAN_LUAJIT_REFERENCE'),
                        help='LuaJIT 2.1 executable for the independent Lua language control')
    parser.add_argument('--zx-only', dest='targets', action='store_false', help='Focused development check; omits native, portable and browser execution')
    parser.add_argument('--trace-reads', action='store_true', help='Record SDK file reads in per-stage evidence beside --output')
    args = parser.parse_args()
    if args.trace_reads and not args.output:
        parser.error('--trace-reads requires --output')
    if args.suite and not args.targets:
        parser.error('Published suite results require every execution target')
    if args.output:
        if args.output.resolve().is_relative_to(ROOT):
            parser.error('--output must be outside the checkout')
        args.output.parent.mkdir(parents=True, exist_ok=True)
    sys.path.insert(0, str(ROOT / 'scripts'))
    from site_coverage import capture
    with TemporaryDirectory() as tmp:
        directory = Path(tmp)
        evidence = directory
        if args.output:
            evidence = Path(mkdtemp(prefix=args.output.stem + '-stages-', dir=args.output.parent))
        with Verification(ROOT, directory, evidence, capture, additional_inputs, args.trace_reads).session() as run:
            jar = reference()
            jars = [jar, artifact('gdx-jnigen-loader', '', LOADER_SHA, '2.5.2'),
                    artifact('gdx-backend-headless', '', HEADLESS_SHA),
                    artifact('gdx-platform', '-natives-desktop', NATIVES_SHA)]
            lua = shutil.which(str(args.lua_reference or 'luajit'))
            if not lua:
                parser.error('LuaJIT reference required. Set --lua-reference to its executable')
            run.prepare([lua], args.targets, jars)
            if args.output and args.targets:
                publish(args.output.with_suffix('.inputs.json'), run.initial)
                publish(args.output.with_suffix('.extra-inputs.json'), run.additional)
            return measure(args, run, jar, lua)


def measure(args, run, jar, lua):
    tmp = run.work
    java = ['java', '-cp', jar]
    api, packages = core_inventory(lines(*java, HERE / 'Inventory.java', jar))
    probes = list(inventory_probes(api))
    run.record('inventory', [], key(probes))
    frontend = frontend_checks(Path(tmp), args.targets, lua)
    upstream, client = client_sources(tmp, probes)
    run.record('clients', [key(probes)], key(run.files()))
    expected = lines(*jvm_command(jar, upstream, native=True, headless=True))
    ts_image = client_image(Path(tmp), client)
    java_image = client_image(Path(tmp), upstream)
    # A client of 81,000 probes runs for about five minutes on a busy computer.
    actual = lines(ROOT / 'ziran', 'run', ts_image, timeout=1800)
    java_client = lines(ROOT / 'ziran', 'run', java_image, timeout=1800)
    compare_stage(run, 'TypeScript on ZX', probes, expected, actual)
    compare_stage(run, 'Java on ZX', probes, expected, java_client)
    targets = {}
    if args.targets:
        # Finish both browser checks before starting the long native builds.
        for execute in (browser_results, native_results):
            for name, image in [('Java', java_image), ('TypeScript', ts_image)]:
                run.check(f'before {name} {execute.__name__}')
                for target, values in execute(image, len(probes)).items():
                    label = f'{name} on {target}'
                    compare_stage(run, label, probes, expected, values)
                    targets[label] = values
    game = replay(Path(tmp), jar)
    run.record('replay', [], key(game))
    run.phase = 'scoring'
    for index, ((owner, method, expr), ref, got, java_result) in enumerate(zip(probes, expected, actual, java_client, strict=True)):
        item = api[probe_key(owner, method)]
        measured = {target: values[index] for target, values in targets.items()}
        passed = all(probe_equal(owner, value, ref, method) for value in (got, java_result, *measured.values()))
        item.setdefault('cases', []).append(dict(expression=expr, expected=ref, typescript=got, java=java_result, targets=measured, passed=passed))
        if item['status'] != 'failing':
            item['status'] = 'passing' if passed else 'failing'
    counts = Counter(entry['status'] for entry in api.values())
    report = dict(version=VERSION, sha256=SHA, natives_sha256=NATIVES_SHA, headless_sha256=HEADLESS_SHA,
                  scope='gdx core', packages=packages,
                  totals=counts, replay=game, frontend=frontend, declarations=list(api.values()), rendering='unmeasured', platforms='unmeasured')
    if args.targets:
        report['measurement_inputs'] = run.initial
        report['measurement_additional_inputs'] = run.additional
    if args.suite:
        report = suite_data(api, game)
    run.check('final')
    run.record('scoring', [args.suite, args.require_complete], key(report))
    if args.output:
        publish(args.output, report)
    if args.suite:
        return int(bool(game['mismatches'] or counts['failing']))
    if args.json:
        print(json.dumps(report))
    else:
        print(f'libGDX {VERSION} core, {len(packages)} packages, {len(probes)} cases per frontend (TypeScript and Java)')
        for kind in ['type', 'nested', 'constructor', 'field', 'method']:
            group = Counter(entry['status'] for entry in api.values() if entry['kind'] == kind)
            print(f"{kind:12} {group['passing']} passing, {group['failing']} failing, {group['untested']} untested")
        for entry in api.values():
            if entry['status'] == 'failing':
                print(entry['signature'], entry['cases'])
        print(f"Petal Catch, {game['ticks']} ticks, {game['checkpoints']} checkpoints per client, "
              f"{len(game['mismatches'])} differences")
        if game['mismatches']:
            print(game['mismatches'][0])
        print('Rendering, platform backends and extensions are outside this score.')
    return int(bool(game['mismatches'] or counts['failing'] or (args.require_complete and counts['untested'])))


if __name__ == '__main__':
    raise SystemExit(main())
