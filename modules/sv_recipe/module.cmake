# sv_recipe (Stream C): the processing recipe model, strict reading, validation (schema + doc 09 §4
# semantic rules), canonical JSON and SHA-256 identity. No GUI, database, file or audio code.
sv_module(sv_recipe
  SOURCES sv_recipe/src/Recipe.cpp sv_recipe/src/RecipeRead.cpp sv_recipe/src/RecipeWrite.cpp
          sv_recipe/src/Validate.cpp sv_recipe/src/NumberText.cpp sv_recipe/src/StrictJson.cpp
  DEPS sv_core)
# Same arithmetic on every compiler: no contraction into fused multiply-adds (doc 11 §2.1).
target_compile_options(sv_recipe PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-ffp-contract=off>)
