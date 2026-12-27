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
    if(mat==15.){
        float fade=smoothstep(10.,37.,distance(p,cam.eye.xyz)+4.*sin(normal.z));
        float gust=sin(dot(p.xz,vec2(.61,.33))+cam.effects.x*2.);
        p.x+=normal.y*(.038*gust+.025*sin(normal.z));
        p.y-=normal.y*.53*fade;
    }
    vec3 right=normalize(cross(vec3(0,1,0),sun));
    vec3 up=cross(sun,right);
    vec3 d=p-cam.center.xyz;
    light=vec3(dot(d,right)/112.,dot(d,up)/112.,.5-dot(d,sun)/440.);
    // Snap the light-space origin to the 2048px shadow map as the camera moves.
    vec2 center=vec2(dot(cam.center.xyz,right),dot(cam.center.xyz,up))/112.;
    light.xy+=center-round(center*1024.)/1024.;
    gl_Position=cam.center.w>0?vec4(light,1):cam.vp*vec4(p,1);
    if(mat<0){
        p+=cam.eye.xyz;
        gl_Position=cam.vp*vec4(p,1);
        gl_Position.z=gl_Position.w;
    }
}
