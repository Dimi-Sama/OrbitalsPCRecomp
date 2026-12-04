# Local Vulkan pipeline seeds

The renderer records pipelines from your own copy of the game in `pipelines.tsv`.
Later sessions can prewarm those pipelines while the game boots.

To reuse the record as a seed on the same game build, copy it here and name it
with the first 32 hex digits of the main module's build ID, followed by `.tsv`.
Keep generated lists local.

[Shader prewarm guide](../../../docs/SHADER_PREWARM.md)
