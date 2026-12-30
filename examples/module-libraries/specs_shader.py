"""Exercise the shared graphics shader entry through all six ZX languages."""
CASES = {
    'graphics/shader': [
        ('m.validateShader("wgsl", "@compute @workgroup_size(1) fn run() {}", "compute", "run")', True),
        ('m.validateShader("wgsl", "@compute @workgroup_size(1) fn run() {}", "fragment", "run")', False),
        ('m.validateShader("glsl", "void main(){gl_Position=vec4(0.0);}", "vertex", "main")', True),
        ('m.validateShader("glsl", "void main( {", "vertex", "main")', False),
        ('m.shaderDiagnostic("wgsl", "@fragment fn main() -> @location(0) vec4f {return vec4f(1.);}", "fragment", "main")', ''),
        ('m.shaderDiagnostic("other", "void main(){}", "vertex", "main")', 'Expected wgsl or glsl'),
        (r'm.validateShader("glsl", "#version 330\n#define C(x) vec4(x)\nvoid main(){gl_Position=C(1.0);}", "vertex", "main")', True),
        ('m.submitShaderProgram(0, "wgsl", "", "")', 'Expected positive program ID'),
        ('m.dropShaderProgram(-1)', 'Expected positive program ID'),
    ],
}
FIXTURES = {'graphics/shader': ['modules/graphics/' + name for name in
                                ('shader.h', 'shader_program.h', 'wgsl.h', 'glsl.h')] + ['modules/cpp/preprocess.h']}
