#version 450
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 color;
layout(location=3) in float material;
layout(push_constant) uniform View { mat4 vp; vec4 eye,center,effects,splash; } cam;
layout(location=0) out vec3 p;
layout(location=1) out vec3 n;
layout(location=2) out vec3 albedo;
layout(location=3) flat out float mat;
layout(location=4) out vec3 light;
const vec3 sun=normalize(vec3(-.65,.54,-.82));
void main(){
    p=position;
    n=normal;
    albedo=color;
    mat=material;
    vec3 right=normalize(cross(vec3(0,1,0),sun));
    vec3 d=p-cam.center.xyz;
    light=vec3(dot(d,right)/112.,dot(d,cross(sun,right))/112.,.5-dot(d,sun)/440.);
    gl_Position=cam.center.w>0?vec4(light,1):cam.vp*vec4(p,1);
    if(mat<0){
        p+=cam.eye.xyz;
        gl_Position=cam.vp*vec4(p,1);
        gl_Position.z=gl_Position.w;
    }
}
