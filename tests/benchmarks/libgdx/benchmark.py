"""Compare fresh processes for the executable libGDX coverage probes."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
from statistics import median
import sys
from tempfile import TemporaryDirectory
from time import perf_counter_ns

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tests/coverage/libgdx'))
import run as suite
import interpolation_cases as curves
import counter_cases as counters

REPLAY_SCOPE = 'Petal Catch checkpoints'
# Classes of the contracts cases that other modules hold.
ELSEWHERE = ('MeshBuilder', 'G3dModelLoader')


def ts_import(name):
    return 'Array as GdxArray' if name == 'com.badlogic.gdx.utils.Array' else name.split('.')[-1]


def collection_or_vector_sources(directory, probes, cases):
    java = directory / 'Reference.java'
    ts = directory / 'client.ts'
    if cases is suite.spawn_cases:
        imports = []
    elif cases is suite.polygon_cases:
        imports = [(suite.PACKAGE + name, 'gdx.c') for name in ('Polygon', 'Polyline', 'Vector2', 'GeometryUtils')]
    elif cases is suite.geometry_cases:
        imports = [(suite.PACKAGE + name, 'geometry.c') for name in ('Circle', 'Ellipse', 'GridPoint2', 'GridPoint3')]
        imports.extend([('com.badlogic.gdx.utils.Scaling', 'gdx.c'),
                        (suite.PACKAGE + 'Vector2', 'gdx.c'), (suite.PACKAGE + 'Rectangle', 'gdx.c'),
                        (suite.PACKAGE + 'Vector3', 'vector3.c')])
    elif cases is suite.gl_cases:
        imports = [(f'com.badlogic.gdx.graphics.GL{version}', 'gl.c') for version in (20, 30, 31, 32)]
    elif cases is suite.color_cases:
        imports = [(cases.OWNER, 'color.c'), ('com.badlogic.gdx.utils.NumberUtils', 'color.c'),
                   (suite.PACKAGE + 'Vector2', 'gdx.c')]
    elif cases is suite.array_extra_cases:
        imports = [('com.badlogic.gdx.utils.' + name, 'arrays.c') for name in ('CharArray', 'BooleanArray')]
        imports.extend(('com.badlogic.gdx.utils.' + name, 'collections.c') for name in ('Array', 'Queue'))
    elif cases in (suite.collections_cases, suite.object_array_cases):
        imports = [('com.badlogic.gdx.utils.Array', 'collections.c'), (suite.PACKAGE + 'GridPoint2', 'geometry.c')]
        if cases is suite.collections_cases:
            imports.extend((cases.PACKAGE + name, 'collections.c') for name, *_ in cases.MAPS)
            imports.extend((cases.PACKAGE + name, 'arrays.c') for name in ('IntArray', 'FloatArray', 'LongArray'))
    elif cases in (suite.scene_cases, suite.listener_cases, suite.xml_cases, suite.dispatch_cases, suite.input_cases,
                   suite.material_cases, suite.surface_cases, suite.bundle_cases, suite.mesh_cases, suite.tree_cases,
                   suite.instance_cases, suite.camera_cases, suite.curve_cases, suite.http_cases,
                   suite.processor_cases, suite.encoding_cases, suite.writer_cases, suite.control_cases,
                   suite.profile_cases, suite.panel_cases, suite.selection_cases, suite.sprite_cases,
                   suite.spatial_cases, suite.heap_cases, suite.vertex_cases, suite.intersect_cases, suite.ray_cases, suite.clip_cases, suite.pool_cases, suite.collection_type_cases, suite.point_set_cases,
                   suite.json_cases, suite.action_cases,
                   suite.layout_cases, suite.table_cases, suite.scroll_cases, suite.viewport_cases, suite.type_cases, suite.math_type_cases, suite.decal_cases, suite.texture_cases, suite.region_cases, suite.tiled_cases, suite.polygon_sprite_cases, suite.nine_patch_cases, suite.drawable_cases, suite.shader_cases, suite.font_cases, suite.bitmap_cases, suite.atlas_cases, suite.mesh_data_cases, suite.builder_cases, suite.uniform_cases, suite.asset_cases, suite.light_cases, suite.particle_cases, suite.widget_cases):
        imports = list(cases.IMPORTS)
        if cases is suite.action_cases:
            scene = 'com.badlogic.gdx.scenes.scene2d.'
            imports += [(scene + name, 'scene.c') for name in ('Event', 'InputEvent', 'InputListener', 'ui.Widget',
                                                          'utils.FocusListener.FocusEvent')]
    elif cases is suite.records_cases:
        material = ('com.badlogic.gdx.graphics.g3d.model.data.ModelMaterial.MaterialType', 'contracts.c')
        imports = [material, ('com.badlogic.gdx.utils.Array', 'collections.c'), ('com.badlogic.gdx.graphics.Color', 'color.c'),
                   (suite.PACKAGE + 'Vector2', 'gdx.c'), (suite.PACKAGE + 'Vector3', 'vector3.c'),
                   (suite.PACKAGE + 'Quaternion', 'math.c')]
    elif cases is suite.contracts_cases:
        imports = [('com.badlogic.gdx.graphics.g3d.model.data.ModelTexture', 'records.c'),
                   ('com.badlogic.gdx.utils.Array', 'collections.c'),
                   (suite.PACKAGE + 'Vector3', 'vector3.c')]
    elif cases is suite.bits_cases:
        imports = [('com.badlogic.gdx.utils.Bits', 'collections.c')]
    elif cases is suite.unicode_cases:
        imports = [('com.badlogic.gdx.utils.CharArray', 'arrays.c')]
    elif cases is suite.distribution_cases:
        imports = [(suite.PACKAGE + 'CumulativeDistribution', 'math.c'),
                   (suite.PACKAGE + 'MathUtils', 'math.c'), (suite.PACKAGE + 'Vector2', 'gdx.c')]
    elif cases is suite.math_cases:
        imports = [(suite.PACKAGE + 'MathUtils', 'math.c')]
    elif cases is suite.arrays_cases:
        imports = [('com.badlogic.gdx.utils.' + name, 'arrays.c') for name, _ in cases.TYPES]
    elif cases in (suite.array_random_cases, suite.array_text_cases):
        imports = [(cases.PACKAGE + name, 'arrays.c') for name in cases.TYPES if name != 'Array']
        imports.append((cases.PACKAGE + 'Array', 'collections.c'))
        if cases is suite.array_random_cases:
            imports.append((suite.random_cases.M, 'math.c'))
    elif cases is suite.random_cases:
        imports = [(cases.M, 'math.c'), (cases.R, 'math.c'), (cases.V + '2', 'gdx.c'),
                   (cases.V + '3', 'vector3.c'), (cases.V + '4', 'vector3.c')]
    elif cases is suite.vector4_cases:
        imports = [(cases.V, 'vector3.c'), (cases.V3, 'vector3.c'), (cases.V2, 'gdx.c'), (cases.CURVE, 'math.c')]
    elif cases is suite.quaternion_cases:
        imports = [(cases.Q, 'math.c'), (cases.M, 'math.c'), (cases.M3, 'math.c'), (cases.V, 'vector3.c')]
    elif cases is suite.matrix4_cases:
        imports = [(cases.M, 'math.c'), (cases.M3, 'math.c'), (cases.A, 'math.c'), (cases.Q, 'math.c'),
                   (cases.V, 'vector3.c'), (cases.RAY, 'vector3.c'), (cases.BOX, 'vector3.c')]
    elif cases is suite.matrix_cases:
        imports = [(cases.M, 'math.c'), (cases.AFFINE, 'math.c'), (cases.V2, 'gdx.c'), (cases.V3, 'vector3.c')]
    elif cases is suite.affine_cases:
        imports = [(cases.AFFINE, 'math.c'), (cases.VECTOR, 'gdx.c')]
    elif cases is suite.frustum_cases:
        imports = [(cases.OBB, 'vector3.c'), (cases.F, 'vector3.c'), (cases.M, 'math.c'), (cases.V, 'vector3.c'), (cases.BOX, 'vector3.c')]
    elif cases is suite.collision_cases:
        imports = [(cases.V, 'vector3.c'), (cases.PLANE, 'vector3.c'), (cases.PLANE + '.PlaneSide', 'contracts.c')]
        imports.extend((cases.PACKAGE + name, 'vector3.c') for name in cases.CLASSES)
    elif cases is suite.rectangle_cases:
        imports = [('com.badlogic.gdx.math.Rectangle', 'gdx.c'), ('com.badlogic.gdx.math.Vector2', 'gdx.c'),
                   ('com.badlogic.gdx.math.Circle', 'geometry.c')]
    elif cases is suite.sorted_list_cases:
        imports = [(cases.PACKAGE + name, 'collections.c') for name in ('SortedIntList', 'Collections')]
    elif cases is suite.array_map_cases:
        imports = [(cases.PACKAGE + name, 'collections.c') for name in cases.NAMES]
        imports.extend([(suite.PACKAGE + 'GridPoint2', 'geometry.c'), (suite.PACKAGE + 'MathUtils', 'math.c'),
                        (suite.PACKAGE + 'Matrix4', 'math.c'),
                        ('com.badlogic.gdx.graphics.g3d.model.data.ModelNodePart', 'records.c')])
    elif cases is suite.pooled_list_cases:
        imports = [(cases.OWNER, 'collections.c')]
    elif cases is suite.ordered_cases:
        imports = [(cases.PACKAGE + name, 'collections.c') for name in cases.NAMES]
    elif cases is suite.set_cases:
        names = ('Array', 'Collections', 'ObjectSet', 'IntSet', 'LongSet', 'ObjectSet.ObjectSetIterator',
                 'IntSet.IntSetIterator', 'LongSet.LongSetIterator')
        imports = [(cases.PACKAGE + name, 'collections.c') for name in names]
        imports += [(cases.PACKAGE + name, 'arrays.c') for name in ('IntArray', 'LongArray')]
        imports.append((suite.PACKAGE + 'GridPoint2', 'geometry.c'))
    elif cases is suite.array_iteration_cases:
        imports = [(cases.PACKAGE + name, 'collections.c') for name in ('Array', 'SnapshotArray', 'DelayedRemovalArray')]
        imports.append((suite.PACKAGE + 'MathUtils', 'math.c'))
    elif cases is suite.ranking_cases:
        imports = [(cases.PACKAGE + name, 'collections.c') for name in ('Sort', 'Select', 'QuickSelect', 'Array')]
    elif cases is suite.iterator_cases:
        names = ('Collections', 'Array', 'Array.ArrayIterator', 'Array.ArrayIterable', 'Queue',
                 'Queue.QueueIterable', *(name for name, *_ in cases.MAPS))
        imports = [(cases.PACKAGE + name, 'collections.c') for name in names]
    elif cases is suite.queue_cases:
        imports = [(cases.LONG, 'collections.c'), ('com.badlogic.gdx.utils.Queue', 'collections.c'),
                   ('com.badlogic.gdx.utils.Queue.QueueIterator', 'collections.c'),
                   ('com.badlogic.gdx.utils.Queue.QueueIterable', 'collections.c'),
                   ('com.badlogic.gdx.math.GridPoint2', 'geometry.c')]
    elif cases is suite.vector_cases:
        imports = [('com.badlogic.gdx.math.Vector2', 'gdx.c'), ('com.badlogic.gdx.math.Vector3', 'vector3.c')]
    else:
        raise ValueError(f'No benchmark imports for {cases.__name__}')

    def helpers(language):
        if cases in (suite.math_cases, suite.gl_cases):
            return ''
        return ''.join(cases.helpers(language))

    java_extra = ts_extra = ''
    if cases in (suite.spawn_cases, suite.viewport_cases, suite.texture_cases, suite.region_cases, suite.tiled_cases, suite.polygon_sprite_cases, suite.nine_patch_cases, suite.drawable_cases, suite.shader_cases, suite.bitmap_cases, suite.atlas_cases):
        java_extra, ts_extra = cases.imports(directory)
    if cases is suite.http_cases:
        java_extra, ts_extra = suite.algorithm_cases.imports(directory)
    if cases is suite.action_cases:
        (directory / 'fixture').mkdir(exist_ok=True)
        java_extra, ts_extra = cases.task_imports(directory)
    if cases is suite.heap_cases:
        java_extra = cases.java_import(directory)
        ts_extra = f'import {{Node as HeapNode}} from "{ROOT}/modules/gdx/arrays.c";\n'
    if cases is suite.selection_cases:
        java_extra = cases.java_import(directory)
    if cases is suite.profile_cases:
        java_extra = cases.java_import(directory)
        ts_extra = f'import {{GL32Calls}} from "{ROOT}/modules/gdx/gl.c";\n'
    if cases is suite.sorted_list_cases:
        java_extra = cases.java_import(directory)
        ts_extra = f'import {{Node as SortedListNode}} from "{ROOT}/modules/gdx/collections.c";\n'
    if cases is suite.layout_cases:
        java_extra = cases.java_import(directory)
        ts_extra = f'import {{Cell as LayoutCell}} from "{ROOT}/modules/gdx/scene.c";\n'
    if cases is suite.array_map_cases:
        java_extra = cases.java_import(directory)
        ts_extra = f'import {{Keys as ArrayMapKeys}} from "{ROOT}/modules/gdx/collections.c";\n'
    if cases in (suite.contracts_cases, suite.records_cases):
        java_extra = cases.java_imports()
        entry = 'contracts' if cases is suite.contracts_cases else 'records'
        names = [name for name in cases.exports().split(', ') if name not in ELSEWHERE]
        ts_extra = f'import {{ {", ".join(names)} }} from "{ROOT}/modules/gdx/{entry}.c";\n'
        if cases is suite.contracts_cases:
            java_extra += ('import com.badlogic.gdx.graphics.g2d.Gdx2DPixmap; '
                           'import com.badlogic.gdx.scenes.scene2d.actions.RepeatAction;\n')
            ts_extra += (f'import {{Gdx2DPixmap}} from "{ROOT}/modules/gdx/pixmaps.c";\n'
                         f'import {{RepeatAction}} from "{ROOT}/modules/gdx/scene.c";\n'
                         f'import {{MeshBuilder}} from "{ROOT}/modules/gdx/records.c";\n'
                         f'import {{G3dModelLoader}} from "{ROOT}/modules/gdx/assets.c";\n')

    java.write_text(java_extra + ''.join(f'import {name};\n' for name, _ in imports) + 'class Reference {\n'
                    + helpers('java') + 'public static void main(String[] args) {\n'
                    + ''.join(f'System.out.println({expr});\n' for _, _, expr in probes) + '}}\n')
    ts.write_text('import {print} from "ziran";\n'
                  + ''.join(f'import {{{ts_import(name)}}} from "{ROOT}/modules/gdx/{file}";\n'
                            for name, file in imports)
                  + ts_extra + helpers('typescript') + 'export function main() {\n'
                  + ''.join(f'print({suite.ts_expression(expr)});\n' for _, _, expr in probes) + '}\n')
    return java, ts


def focused_sources(directory, probes):
    java = directory / 'Reference.java'
    ts = directory / 'client.ts'
    java.write_text(curves.java_imports() + '''
        import com.badlogic.gdx.math.WindowedMean;
        import com.badlogic.gdx.math.FloatCounter;
        import com.badlogic.gdx.math.Vector2;
        import com.badlogic.gdx.math.Vector3;
        class Reference {
    ''' + ''.join(counters.helpers('java')) + curves.helpers('java') + 'public static void main(String[] args) {\n'
        + ''.join(f'System.out.println({expr});\n' for _, _, expr in probes) + '}}\n')
    ts.write_text(f'''import {{print}} from "ziran";
        import {{Vector2}} from "{ROOT}/modules/gdx/gdx.c";
        import {{Vector3}} from "{ROOT}/modules/gdx/vector3.c";
        import {{FloatCounter, WindowedMean, {curves.exports()}}} from "{ROOT}/modules/gdx/math.c";
    ''' + ''.join(counters.helpers('typescript')) + curves.helpers('typescript') + 'export function main() {\n'
        + ''.join(f'print({suite.ts_expression(expr)});\n' for _, _, expr in probes) + '}\n')
    return java, ts


def digest(path):
    with path.open('rb') as source:
        return hashlib.file_digest(source, 'sha256').hexdigest()


def inputs():
    paths = [ROOT / 'build' / name for name in ('ziran-compile', 'ziran-run', 'zx-modules.so')]
    for directory in (ROOT / 'modules/gdx', suite.HERE):
        paths.extend(p for p in directory.iterdir() if p.suffix in {
            '.py', '.java', '.json', '.c', '.h', '.ts', '.bindings'})
    paths.extend([Path(__file__).resolve(), suite.REPLAY_GAME, ROOT / 'modules/text/ziran_text.h',
                  ROOT / 'modules/bytes/ieee754.h', ROOT / 'modules/math/random.h',
                  ROOT / 'modules/math/ziran_math.h', ROOT / 'modules/math/ziran_batch.h',
                  ROOT / 'modules/math/ziran_vector.h', ROOT / 'modules/math/ziran_polygon.h',
                  ROOT / 'modules/math/ziran_distribution.h',
                  ROOT / 'modules/math/ziran_vector3.h', ROOT / 'modules/math/ziran_matrix3.h',
                  ROOT / 'modules/math/ziran_matrix4.h', ROOT / 'modules/math/ziran_quaternion.h',
                  ROOT / 'modules/ui/components.h'])
    return {str(p.relative_to(ROOT)): digest(p) for p in sorted(paths)}


# Each focused command owns one subset of the aggregate probe list.
WORKLOADS = {
    'geometry': ('geometry and base vectors', suite.geometry_cases),
    'polygon': ('polygons, polylines and geometry utilities', suite.polygon_cases),
    'gl': ('GL constants', suite.gl_cases),
    'gl-profile': ('GL profiling interceptors', suite.profile_cases),
    'color': ('Color', suite.color_cases),
    'array-extra': ('BooleanArray and CharArray', suite.array_extra_cases),
    'maps': ('maps', suite.collections_cases),
    'object-array': ('generic arrays', suite.object_array_cases),
    'xml-elements': ('XML elements, attributes and descendant lookup', suite.xml_cases),
    'interfaces': ('Vector, Drawable and Layout dispatch', suite.dispatch_cases),
    'input-config': ('Onscreen keyboard configuration and validation', suite.input_cases),
    'materials': ('3D color, scalar, blend and depth attributes', suite.material_cases),
    'surfaces': ('3D light lists, texture descriptors, UVs and cubemaps', suite.surface_cases),
    'attribute-sets': ('Sorted attributes, material copies and environment lights', suite.bundle_cases),
    'mesh-parts': ('Vertex interpolation, mesh parts, renderables and keyframes', suite.mesh_cases),
    'model-nodes': ('Model hierarchy, transforms, bones and lifecycle', suite.tree_cases),
    'cameras': ('Orthographic and perspective camera transforms', suite.camera_cases),
    'model-instances': ('Model instance selection, animation and material ownership', suite.instance_cases),
    'paths': ('Bezier and spline paths', suite.curve_cases),
    'requests': ('HTTP requests and builders', suite.http_cases),
    'processors': ('Input processors and event queues', suite.processor_cases),
    'base64': ('Base64 maps and UTF-8 strings', suite.encoding_cases),
    'json-output': ('JSON string and writer output', suite.writer_cases),
    'controls': ('Scene2D stacks and progress bars', suite.control_cases),
    'panels': ('Image and SplitPane layout and input', suite.panel_cases),
    'selection': ('Scene2D ordered selection and cancellation', suite.selection_cases),
    'sprites': ('Sprite geometry, color and UV coordinates', suite.sprite_cases),
    'quadtree': ('Float quadtree subdivision and searches', suite.spatial_cases),
    'binary-heap': ('Binary heaps and node priorities', suite.heap_cases),
    'vertex-layouts': ('Vertex layouts and read-only iteration', suite.vertex_cases),
    'collection-types': ('Collection aliases, constructors and assignability', suite.collection_type_cases),
    'point-sets': ('Grid lines, convex hulls and ear-clipping triangulation', suite.point_set_cases),
    'pools': ('Object reuse, suppliers, reset and class registration', suite.pool_cases),
    'clipping': ('Polygon clipping, triangle splitting and separation vectors', suite.clip_cases),
    'ray-queries': ('3D intersections, ray hits, bounds and separating axes', suite.ray_cases),
    'intersections': ('2D intersections, distances and overlaps', suite.intersect_cases),
    'json-values': ('JSON values, tree layout and iterators', suite.json_cases),
    'records': ('records', suite.records_cases),
    'scene': ('Scene2D actors, groups and events', suite.scene_cases),
    'listeners': ('Scene2D event dispatch and pointer gestures', suite.listener_cases),
    'actions': ('Scene2D actions', suite.action_cases),
    'texture-atlas': ('Texture atlas regions, trimmed sprites and patch construction', suite.atlas_cases),
    'bitmap-fonts': ('Bitmap font texture pages, quad caches and batch submissions', suite.bitmap_cases),
    'glyph-runs': ('Bitmap font metrics, glyph lookup, wrapping and kerning', suite.font_cases),
    'mesh-data': ('Client vertex arrays, indexed bounds, transforms and mesh assembly', suite.mesh_data_cases),
    'mesh-builder': ('Interleaved vertex data, mesh parts and indices', suite.builder_cases),
    'shader-inputs': ('Default shader inputs and attribute mask validation', suite.uniform_cases),
    'shaders': ('Shader programs, uniforms and GL20 dispatch', suite.shader_cases),
    'drawables': ('Scene2D drawables and image batch dispatch', suite.drawable_cases),
    'nine-patch': ('NinePatch layout and batch submissions', suite.nine_patch_cases),
    'polygon-sprites': ('Polygon regions and sprite vertices', suite.polygon_sprite_cases),
    'tiled-images': ('Tiled map image layers, tile aliases and flipped objects', suite.tiled_cases),
    'regions': ('Texture regions, splitting and sprite coordinates', suite.region_cases),
    'textures': ('Texture data, GL uploads and material binding', suite.texture_cases),
    'decals': ('Decal transforms, texture regions and blending', suite.decal_cases),
    'math-types': ('Math and camera runtime types and interpolation inheritance', suite.math_type_cases),
    'runtime-types': ('Runtime type identity and reflection', suite.type_cases),
    'viewports': ('Viewport, picking and scissor transforms', suite.viewport_cases),
    'scroll': ('Scene2D scrolling, gestures and fling motion', suite.scroll_cases),
    'tables': ('Scene2D table layout and cell ownership', suite.table_cases),
    'layout': ('Scene2D values and cell constraints', suite.layout_cases),
    'assets': ('Loader and atlas settings', suite.asset_cases),
    'lighting': ('Environment lights and ambient lighting', suite.light_cases),
    'particle-spawn': ('3D particle curves and spawn shapes', suite.spawn_cases),
    'particles': ('Particle editor settings and curves', suite.particle_cases),
    'widgets': ('Scene2D widgets and containers', suite.widget_cases),
    'contracts': ('contracts', suite.contracts_cases),
    'math-extensions': ('interpolation and counters', (curves, counters)),
    'bits': ('Bits', suite.bits_cases),
    'array-text': ('array strings', suite.array_text_cases),
    'distribution': ('weighted sampling', suite.distribution_cases),
    'math-utils': ('MathUtils', suite.math_cases),
    'arrays': ('primitive arrays', suite.arrays_cases),
    'array-random': ('array sampling', suite.array_random_cases),
    'random': ('seeded streams and directions', suite.random_cases),
    'vector4': ('4D vectors', suite.vector4_cases),
    'vectors': ('vector extensions', suite.vector_cases),
    'sorted-list': ('sorted integer lists', suite.sorted_list_cases),
    'array-map': ('array-backed maps', suite.array_map_cases),
    'pooled-list': ('pooled linked lists', suite.pooled_list_cases),
    'ordered': ('OrderedMap and OrderedSet', suite.ordered_cases),
    'sets': ('ObjectSet, IntSet and LongSet', suite.set_cases),
    'array-iteration': ('SnapshotArray and DelayedRemovalArray', suite.array_iteration_cases),
    'ranking': ('sorting and ranked selection', suite.ranking_cases),
    'iterators': ('collection iterators', suite.iterator_cases),
    'queue': ('Queue and LongQueue', suite.queue_cases),
    'unicode': ('CharArray Unicode', suite.unicode_cases),
    'rectangle': ('Rectangle', suite.rectangle_cases),
    'matrix': ('3x3 matrices', suite.matrix_cases),
    'quaternion': ('quaternions', suite.quaternion_cases),
    'matrix4': ('4x4 matrices', suite.matrix4_cases),
    'affine': ('affine transforms', suite.affine_cases),
    'frustum': ('frustum', suite.frustum_cases),
    'collision': ('collision primitives', suite.collision_cases),
}


def group_probes(cases):
    if isinstance(cases, tuple):
        for group in cases:
            yield from group.cases()
        return
    if cases is suite.geometry_cases:
        yield from suite.vector_rectangle_cases()
        yield from suite.vector3_cases()
    yield from cases.cases()


def all_probes():
    probes = list(suite.cases())
    focused = Counter(p for _, cases in WORKLOADS.values() for p in group_probes(cases))
    expected = Counter(probes)
    if focused != expected:
        missing = sum((expected - focused).values())
        extra = sum((focused - expected).values())
        raise ValueError(f'Focused workloads have {missing} missing and {extra} extra probes')
    return probes


def validate_outputs(probes, outputs):
    if set(outputs) != {'libgdx-jvm', 'java-zx', 'typescript-zx'}:
        raise ValueError('expected exactly the JVM, Java ZX and TypeScript ZX outputs')
    reference = outputs['libgdx-jvm']
    if probes is None:
        clients = {key: outputs[key] for key in ('java-zx', 'typescript-zx')}
        game = suite.replay_result(reference, clients)
        if game['mismatches']:
            raise ValueError(f"Petal Catch diverged: {game['mismatches'][:3]}")
        return dict(cases=game['checkpoints'], replay=game)
    for name, values in outputs.items():
        if not values or len(values) != len(probes):
            raise ValueError(f'{name} returned {len(values)} of {len(probes)} values')
        mismatches = [(p[2], got, ref) for p, got, ref in zip(probes, values, reference, strict=True)
                      if not suite.probe_equal(p[0], got, ref, p[1])]
        if mismatches:
            raise ValueError(f'{name}: {len(mismatches)} mismatches, first 8 {mismatches[:8]}')
    return dict(cases=len(probes))


def reference_requirements(workload):
    """Use the same pinned JVM libraries for measurement and archive verification."""
    if workload is None:
        workload = 'executable-probes'
    headless = workload in ('layout', 'tables', 'scroll', 'viewports', 'textures', 'regions', 'tiled-images', 'polygon-sprites', 'nine-patch', 'bitmap-fonts', 'texture-atlas', 'drawables', 'mesh-data', 'shaders', 'gl-profile', 'executable-probes')
    native = workload in ('clipping', 'ray-queries', 'frustum', 'matrix4', 'cameras', 'scroll', 'viewports', 'mesh-data', 'shaders', 'executable-probes')
    return native, headless


def measure(directory, workload, rounds):
    jar = suite.reference()
    before = inputs()
    if workload == 'replay':
        scope = REPLAY_SCOPE
        probes = None
        java, ts, reference = suite.replay_sources(directory, jar)
    elif workload is None:
        scope = 'all executable probes'
        probes = all_probes()
        java, ts = suite.client_sources(directory, probes)
    else:
        scope, cases = WORKLOADS[workload]
        probes = list(group_probes(cases))
        if workload == 'math-extensions':
            java, ts = focused_sources(directory, probes)
        else:
            java, ts = collection_or_vector_sources(directory, probes, cases)
    native, headless = reference_requirements(workload)
    if workload != 'replay':
        reference = suite.jvm_command(jar, java, native=native, headless=headless)
    commands = {'libgdx-jvm': reference}
    images = {}
    for source, frontend in [(java, 'java-zx'), (ts, 'typescript-zx')]:
        image = directory / (frontend + '.zx')
        start = perf_counter_ns()
        suite.build_client(source, image)
        images[frontend] = dict(build_ns=perf_counter_ns() - start, bytes=image.stat().st_size,
                                sha256=digest(image))
        commands[frontend] = [ROOT / 'build/ziran-run', image]
    outputs = {name: suite.lines(*command) for name, command in commands.items()}
    evidence = validate_outputs(probes, outputs)
    samples = {name: [] for name in commands}
    names = list(commands)
    for i in range(rounds):
        offset = i % len(names)
        for name in names[offset:] + names[:offset]:
            start = perf_counter_ns()
            values = suite.lines(*commands[name])
            elapsed = perf_counter_ns() - start
            if values != outputs[name]:
                raise ValueError(f'{name} output changed during timing')
            samples[name].append(elapsed)
    after = inputs()
    if before != after:
        raise ValueError(f'Changed inputs: {[p for p in before.keys() | after.keys() if before.get(p) != after.get(p)]}')
    return dict(scope=scope,
                **evidence, version=suite.VERSION, jar_sha256=suite.SHA,
                natives_sha256=suite.NATIVES_SHA if native else None,
                headless_sha256=suite.HEADLESS_SHA if headless else None,
                java=suite.lines('java', '--version')[0], inputs=before, images=images,
                samples_ns=samples, median_ns={k: median(v) for k, v in samples.items()})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--replay', dest='workload', action='store_const', const='replay', help=REPLAY_SCOPE)
    for flag, (description, _) in WORKLOADS.items():
        group.add_argument('--' + flag, dest='workload', action='store_const', const=flag, help=description)
    parser.add_argument('--rounds', type=int, default=6)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if args.rounds < 1:
        parser.error('rounds must be positive')
    with TemporaryDirectory() as tmp:
        result = measure(Path(tmp), args.workload, args.rounds)
    if args.output:
        args.output.write_text(json.dumps(result, indent=2) + '\n')
    print(result['scope'], result['cases'], 'cases, medians (ns)', result['median_ns'])


if __name__ == '__main__':
    main()
