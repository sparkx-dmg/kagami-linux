in vec2 aPos;

uniform mat4 uMvp;
uniform vec2 uSize;

out vec2 vLocalPos;
out vec2 vUv;

void main() {
    vLocalPos = aPos * uSize;
    vUv = aPos;
    gl_Position = uMvp * vec4(vLocalPos, 0.0, 1.0);
}
