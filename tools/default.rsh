@sampler base_map "diffuse"

@all
varying vec2 tc;

@vertex

void main()
{
    tc = rox_MultiTexCoord0.xy;
    gl_Position = rox_ModelViewProjectionMatrix * rox_Vertex;
}

@fragment
uniform sampler2D base_map;

void main()
{
    rox_FragColor = texture2D(base_map, tc);
}
