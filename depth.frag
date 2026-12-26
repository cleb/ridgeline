#version 450
layout(location=1) in vec3 n;
layout(location=3) flat in float mat;
layout(binding=1) uniform sampler2D pine;
void main(){
    if(mat==15.)discard;
    if(mat==6. && texture(pine,n.xy).a<.32)discard;
}
