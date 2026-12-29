#version 330 core

in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;

out vec2 fragTexCoord;
out vec4 fragColor;
out vec3 fragNormal;
out vec3 fragPosition;
out vec2 fragSphere; // MAT_TEXGEN_SPHERE: 0..1 by how the normal faces the camera

uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matView;

void main()
{
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;

    // MODEL SPACE → WORLD SPACE
    vec4 worldPosition = matModel * vec4(vertexPosition, 1.0);

    fragPosition = worldPosition.xyz;

    // NORMAL → WORLD SPACE
    fragNormal = normalize(mat3(matModel) * vertexNormal);

    // per vertex, as the Wii and the 3DS do it
    fragSphere = normalize(mat3(matView) * fragNormal).xy * 0.5 + 0.5;

    gl_Position = mvp * vec4(vertexPosition, 1.0);
}