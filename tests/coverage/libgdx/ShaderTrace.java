package probes;

import com.badlogic.gdx.Application;
import com.badlogic.gdx.Gdx;
import com.badlogic.gdx.graphics.GL20;
import com.badlogic.gdx.graphics.glutils.ShaderProgram;
import java.lang.reflect.Array;
import java.lang.reflect.Proxy;
import java.nio.IntBuffer;

/** Records requests at the GL20 boundary. No shader is executed here. */
public final class ShaderTrace {
    public String log = "";
    private int stage = 40, program = 70;

    public Application app() {
        return Gdx.app;
    }
    private int held;
    private static int sum() {
        int n = 0;
        for (String word : ShaderProgram.getManagedStatus().split(" "))
            if (word.matches("[0-9]+"))
                n += Integer.parseInt(word);
        return n;
    }
    /** The programs made since prepare; other cases leave applications with some. */
    public String status() {
        return ShaderProgram.getManagedStatus().startsWith("Managed shaders/app: { ")
            + "/" + (sum() - held);
    }
    public String line(String s) {
        return s.replace('\n', '|');
    }

    private void record(String name, Object[] args) {
        log += name;
        if (args == null)
            return;
        for (Object item : args) {
            if (item instanceof IntBuffer)
                continue;
            if (item.getClass().isArray()) {
                log += "/[";
                for (int i = 0; i < Array.getLength(item); i++) {
                    if (item instanceof int[])
                        log += Array.getInt(item, i) + ",";
                    else
                        log += (int) (Array.getFloat(item, i) * 4) + ",";
                }
                log += "]";
            } else if (item instanceof Float)
                log += "/" + (int) (((Float) item) * 4);
            else
                log += "/" + item;
        }
    }

    public void prepare(int failure) {
        ShaderProgram.clearAllShaderPrograms(Gdx.app);
        held = sum();
        ShaderProgram.pedantic = true;
        ShaderProgram.prependVertexCode = "";
        ShaderProgram.prependFragmentCode = "";
        Gdx.gl = Gdx.gl20 = (GL20) Proxy.newProxyInstance(
            GL20.class.getClassLoader(), new Class<?>[] {GL20.class}, (p, m, a) -> {
                String name = m.getName();
                record(name, a);
                switch (name) {
                    case "glCreateShader":
                        return failure == 1 ? 0 : ++stage;
                    case "glGetShaderiv":
                        ((IntBuffer) a[2])
                            .put(0,
                                failure == 2 || failure == 3 && (Integer) a[0] == 42
                                    ? 0
                                    : 1);
                        return null;
                    case "glGetShaderInfoLog":
                        return "bad stage " + a[0];
                    case "glCreateProgram":
                        return failure == 4 ? 0 : ++program;
                    case "glGetProgramiv":
                        int query = (Integer) a[1];
                        if (query == GL20.GL_LINK_STATUS)
                            ((IntBuffer) a[2]).put(0, failure == 5 ? 0 : 1);
                        else if (query == GL20.GL_ACTIVE_UNIFORMS
                            || query == GL20.GL_ACTIVE_ATTRIBUTES)
                            ((IntBuffer) a[2]).put(0, 2);
                        else
                            throw new AssertionError(query);
                        return null;
                    case "glGetProgramInfoLog":
                        return failure == 5 ? "bad link" : "linked";
                    case "glGetActiveUniform":
                    case "glGetActiveAttrib":
                        int index = (Integer) a[1];
                        boolean uniform = name.equals("glGetActiveUniform");
                        ((IntBuffer) a[2]).put(0, 1 + index);
                        ((IntBuffer) a[3]).put(0, (uniform ? 35666 : 35664) + index);
                        return (uniform ? "u" : "a") + index;
                    case "glGetUniformLocation":
                    case "glGetAttribLocation":
                        if (a[1].equals("absent"))
                            return -1;
                        return (name.equals("glGetUniformLocation") ? 10 : 20)
                            + (a[1].equals("u0") || a[1].equals("a0") ? 0
                                    : a[1].equals("later")            ? 7
                                                                      : 1);
                    default:
                        if (m.getReturnType() != void.class)
                            throw new AssertionError(m);
                        return null;
                }
            });
    }
}
