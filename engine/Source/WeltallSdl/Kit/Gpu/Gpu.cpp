#include "Kit/Gpu/Gpu.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_properties.h>

namespace SdlKit
{
	SDL_GPUDevice* CreateGpuDevice()
	{
#ifdef NDEBUG
		constexpr bool bDebug = false;
#else
		constexpr bool bDebug = true;
#endif
		const SDL_PropertiesID Properties = SDL_CreateProperties();
		SDL_SetBooleanProperty(Properties, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, (ShaderFormats & SDL_GPU_SHADERFORMAT_SPIRV) != 0);
		SDL_SetBooleanProperty(Properties, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_MSL_BOOLEAN, (ShaderFormats & SDL_GPU_SHADERFORMAT_MSL) != 0);
		SDL_SetBooleanProperty(Properties, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, bDebug);
		// What nothing here draws with: a handheld's GPU may do without, and would be refused for it otherwise.
		SDL_SetBooleanProperty(Properties, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_ANISOTROPY_BOOLEAN, false);
		SDL_SetBooleanProperty(Properties, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_CLIP_DISTANCE_BOOLEAN, false);
		SDL_SetBooleanProperty(Properties, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_INDIRECT_DRAW_FIRST_INSTANCE_BOOLEAN, false);
		SDL_GPUDevice* const Device = SDL_CreateGPUDeviceWithProperties(Properties);
		SDL_DestroyProperties(Properties);
		return Device;
	}

	SDL_GPUShader* CreateShader(SDL_GPUDevice* Device, const FShaderCode& Code, SDL_GPUShaderStage Stage, const FShaderBindings& Bindings)
	{
		SDL_GPUShaderCreateInfo Info{};
		const SDL_GPUShaderFormat Formats = SDL_GetGPUShaderFormats(Device);
		if ((Formats & SDL_GPU_SHADERFORMAT_SPIRV) != 0)
		{
			Info.format = SDL_GPU_SHADERFORMAT_SPIRV;
			Info.code = Code.Spirv.data();
			Info.code_size = Code.Spirv.size();
		}
		else if ((Formats & SDL_GPU_SHADERFORMAT_MSL) != 0 && !Code.Msl.empty())
		{
			Info.format = SDL_GPU_SHADERFORMAT_MSL;
			Info.code = Code.Msl.data();
			Info.code_size = Code.Msl.size() - 1;
		}
		else
		{
			SDL_SetError("The GPU takes none of the shader formats the program has");
			return nullptr;
		}
		Info.entrypoint = Code.Entry;
		Info.stage = Stage;
		Info.num_samplers = Bindings.Samplers;
		Info.num_storage_textures = Bindings.StorageTextures;
		Info.num_storage_buffers = Bindings.StorageBuffers;
		Info.num_uniform_buffers = Bindings.UniformBuffers;
		return SDL_CreateGPUShader(Device, &Info);
	}
}
