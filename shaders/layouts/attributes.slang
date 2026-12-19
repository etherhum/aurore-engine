// attributes.slang - what the C++ generator (tools/gpu_layout_gen) reads besides the layout itself.
//
// [CppDefault("...")] on a field is the initializer of the generated C++ member (the list's content
// for a vector, matrix or array). A field without it starts at zero. Shaders ignore it.
[__AttributeUsage(_AttributeTargets.Var)]
struct CppDefaultAttribute {
    string value;
};
