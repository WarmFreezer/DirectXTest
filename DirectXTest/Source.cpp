#include <random>
#include <chrono>
#include <vector>
#include <fstream>
#include <d3d11.h>
#include <iostream>
#include <d3dcompiler.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

struct Point
{
	float x, y;
	unsigned int inside, padding;
};

const char* shaderCode =
R"(
		struct RandomPoint
		{
			float x;
			float y;
			uint insideCircle;
			uint padding;
		};

		RWStructuredBuffer<RandomPoint> InputPoints : register(u0);
		RWStructuredBuffer<uint> ResultBuffer : register(u1);

		[numthreads(256, 1, 1)]
		void main(uint3 DTid : SV_DispatchThreadID)
		{
			uint idx = DTid.x;
    
			float x = InputPoints[idx].x;
			float y = InputPoints[idx].y;
    
			float distSqr = x * x + y * y;
			uint inside = (distSqr <= 1.0f) ? 1 : 0;
    
			InputPoints[idx].insideCircle = inside;
			InterlockedAdd(ResultBuffer[0], inside);
		}
	)";

int main()
{
	//Display Available Adapters
	IDXGIFactory* factory = nullptr;
	CreateDXGIFactory(__uuidof(IDXGIFactory), (void**)&factory);

	std::cout << "Available GPUs: \n";

	IDXGIAdapter* adapter = nullptr;
	unsigned int adapterIndex = 0;
	while (factory->EnumAdapters(adapterIndex, &adapter) != DXGI_ERROR_NOT_FOUND)
	{
		DXGI_ADAPTER_DESC desc;
		adapter->GetDesc(&desc);
		std::wcout << L"[" << adapterIndex << L"] " << desc.Description << L"\n";
		adapter->Release();
		adapterIndex++;
	}
	std::cout << std::endl;

	//Select Adapter
	unsigned int selectAdapter = 0;
	std::cout << "Which adapter would you like to select? ";
	std::cin >> selectAdapter;

	factory->EnumAdapters(selectAdapter, &adapter);
	
	//Import Shader Code
	/*std::ifstream shaderFile("Source.hlsl");
	std::ostringstream shaderStream;
	shaderStream << shaderFile.rdbuf();
	const char* shaderCode = shaderStream.str().c_str();*/

	//Device Creation
	ID3D11Device* device = nullptr;
	ID3D11DeviceContext* context = nullptr;

	D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context);

	//Compile Shader 
	ID3DBlob* shaderBlob = nullptr;
	ID3DBlob* errorBlob = nullptr;

	HRESULT hr = D3DCompile(shaderCode, strlen(shaderCode), nullptr, nullptr, nullptr, "main", "cs_5_0", 0, 0, &shaderBlob, &errorBlob);

	//Check for compilation errors
	if (FAILED(hr))
	{
		if (errorBlob)
		{
			std::cout << "Shader Compilation Error: " << static_cast<const char*>(errorBlob->GetBufferPointer()) << std::endl;
			errorBlob->Release();
		}
		return 1;
	}

	//Create Compute Shader
	ID3D11ComputeShader* computeShader = nullptr;
	device->CreateComputeShader(shaderBlob->GetBufferPointer(), shaderBlob->GetBufferSize(), nullptr, &computeShader);

	shaderBlob->Release();
	
	//Generate random pts
	const int numPoints = 100000000;
	std::vector<Point> points(numPoints);

	std::random_device rd;
	std::mt19937 gen(rd());
	std::uniform_real_distribution<float> dist(-1.0f, 1.0f);

	for (auto& p : points)
	{
		p.x = dist(gen);
		p.y = dist(gen);
		p.inside = 0;
		p.padding = 0;
	}

	//Create Buffers
	D3D11_BUFFER_DESC bufDesc = {};
	bufDesc.ByteWidth = sizeof(Point) * numPoints;
	bufDesc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
	bufDesc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
	bufDesc.StructureByteStride = sizeof(Point);

	D3D11_SUBRESOURCE_DATA initData = {};
	initData.pSysMem = points.data();

	ID3D11Buffer* pointBuffer = nullptr;
	device->CreateBuffer(&bufDesc, &initData, &pointBuffer);

	//Create UAV
	D3D11_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
	uavDesc.Format = DXGI_FORMAT_UNKNOWN;
	uavDesc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
	uavDesc.Buffer.NumElements = numPoints;

	ID3D11UnorderedAccessView* pointUAV = nullptr;
	device->CreateUnorderedAccessView(pointBuffer, &uavDesc, &pointUAV);

	//Result Buffer
	bufDesc.ByteWidth = sizeof(unsigned int);
	bufDesc.Usage = D3D11_USAGE_DEFAULT;
	bufDesc.StructureByteStride = sizeof(unsigned int);

	unsigned int zero = 0;
	initData.pSysMem = &zero;
	
	ID3D11Buffer* resultBuffer = nullptr;
	device->CreateBuffer(&bufDesc, &initData, &resultBuffer);

	uavDesc.Buffer.NumElements = 1;

	ID3D11UnorderedAccessView* resultUAV = nullptr;
	device->CreateUnorderedAccessView(resultBuffer, &uavDesc, &resultUAV);

	//Create staging buffer for result readback
	bufDesc.Usage = D3D11_USAGE_STAGING;
	bufDesc.BindFlags = 0;
	bufDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	
	ID3D11Buffer* stagingBuffer = nullptr;
	device->CreateBuffer(&bufDesc, nullptr, &stagingBuffer);

	//Run Compute Shader
	context->CSSetShader(computeShader, nullptr, 0);

	ID3D11UnorderedAccessView* uavs[] = { pointUAV, resultUAV };
	context->CSSetUnorderedAccessViews(0, 2, uavs, nullptr);

	context->Dispatch((numPoints + 255) / 256, 1, 1);

	//Read back result
	context->CopyResource(stagingBuffer, resultBuffer);

	D3D11_MAPPED_SUBRESOURCE mapped;
	context->Map(stagingBuffer, 0, D3D11_MAP_READ, 0, &mapped);
	unsigned int insideCount = *static_cast<unsigned int*>(mapped.pData);
	context->Unmap(stagingBuffer, 0);

	//Calculate Pi
	float pi = 4.0f * static_cast<float>(insideCount) / static_cast<float>(numPoints);

	std::cout << "Monte Carlo Pi Estimation (DirectX 11)\n";
	std::cout << "======================================\n";
	std::cout << "Samples: " << numPoints << "\n";
	std::cout << "Inside circle: " << insideCount << "\n";
	std::cout << "Estimated Pi: " << pi << "\n";
	std::cout << "Error: " << abs(pi - 3.14159265f) << "\n";

	// Cleanup
	stagingBuffer->Release();
	resultUAV->Release();
	resultBuffer->Release();
	pointUAV->Release();
	pointBuffer->Release();
	computeShader->Release();
	context->Release();
	device->Release();

    return 0;
}
