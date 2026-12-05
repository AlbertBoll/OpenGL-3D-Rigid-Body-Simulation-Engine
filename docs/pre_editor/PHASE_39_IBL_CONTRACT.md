# Forward receiver environment sampling

An enabled scene with a published HDR environment supplies its immutable generation to a synchronous frame submission. The submission holds the lease until its color passes finish issuing commands. Ordinary scene views and saved-camera scene thumbnails use the same inputs. A context without the sampler capacity for the enabled path returns a typed submission error. The resource owner continues to control publication, refusal and retirement.

| Input | Meaning |
| --- | --- |
| Diffuse cube | Linear, cosine-weighted radiance stored as E/π. Sample level zero in the mapped normal direction. |
| Specular cube | Linear GGX-prefiltered radiance. Sample the reflected view vector at perceptual roughness times the last published mip index. |
| BRDF LUT | RG stores the Schlick scale and bias. Look up `(N·V, roughness)` and form `F0 × R + G`. Compatible environments share the existing LUT. |
| Rotation and scale | Both cube directions use the same inverse yaw as the sky. Multiply the indirect sum once by the published radiance scale and authored IBL intensity. Background intensity is an independent display control. |

The receiver uses the direct material's mapped normal, albedo, metallic fraction and dielectric reflectance. With `S = clamp(F0 × R + G, 0, 1)`, the indirect diffuse weight is `(1 − S) × (1 − metallic) × albedo`. The specular weight is `S`. Material AO multiplies their sum. Direct illumination, individual direct shadows and emission retain their existing accumulation paths. A disabled or unavailable environment uses the previous ambient fill. An enabled environment at intensity zero contributes zero indirect light.

The three read-only sampled textures occupy previously unused view units 19–21. The submission restores the prior native textures and sampler objects before returning. Rotation, scaled intensity and mip count occupy reserved components of the existing frame uniform block. A submission with IBL disabled or awaiting its first published environment uses a zero mip count to select compatibility shading. The cascade distances keep their existing `x` components, uniform block size and offsets. All materials share the three lighting textures.

Each viewport tracks the published sky generation together with its scene dependencies and sampling values. A numeric drag previews the current draft. Committing it uses the existing scene command and Undo history. Rotation, brightness, intensity and visibility use the published products directly. The current scene-color target and display response continue to limit visible highlight detail. Local reflection volumes, parallax correction and spatial indirect diffuse sampling remain prospective.
