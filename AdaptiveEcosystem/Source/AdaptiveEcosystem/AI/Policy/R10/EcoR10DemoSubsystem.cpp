// R10 데모 — 켜기·땅 훑기·풀기·그리기·카메라·녹화 (머리말 EcoR10DemoSubsystem.h).

#include "AI/Policy/R10/EcoR10DemoSubsystem.h"

#include "AI/Policy/R10/EcoR10Core.h"
#include "AI/Policy/R10/EcoR10DemoMap.h"
#include "Creature/Representation/EcoCreatureAnimInstance.h"
#include "Creature/Representation/EcoCreatureAnimationProfile.h"
#include "Creature/Representation/EcoCreatureRepresentationActor.h"
#include "Creature/Representation/EcoCreatureVisualState.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "Components/TextRenderComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ContentStreaming.h"
#include "Debug/DebugDrawService.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/Pawn.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Landscape.h"
#include "LandscapeProxy.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"

#include <cmath>
#include <limits>
#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogEcoR10Demo, Log, All);

// -----------------------------------------------------------------------------
// 설정
// -----------------------------------------------------------------------------
namespace EcoR10DemoImpl
{
	static TAutoConsoleVariable<int32> CVarDemo(TEXT("eco.R10Demo"), 0,
		TEXT("R10 데모: 1 = 파이썬에서 배운 R10 두뇌 16 종을 이 맵 위에서 실시간으로 (서버·단독). 0 = 끔 (Play 중이면 바로 멈춤)."),
		FConsoleVariableDelegate::CreateStatic(&UEcoR10DemoSubsystem::OnCVarChanged), ECVF_Default);
	static TAutoConsoleVariable<FString> CVarDir(TEXT("eco.R10Demo.Dir"), TEXT(""),
		TEXT("R10 데모 두뇌 폴더 (species.txt + <종>.r10brain). 비면 <프로젝트>/Saved/R10Demo."), ECVF_Default);
	static TAutoConsoleVariable<int32> CVarArea(TEXT("eco.R10Demo.Area"), 300,
		TEXT("R10 데모 영역 한 변 (m, 60 ~ 1000). 플레이어 시작점 둘레 정사각."), ECVF_Default);
	static TAutoConsoleVariable<float> CVarCell(TEXT("eco.R10Demo.Cell"), 1.0f,
		TEXT("R10 데모 지형 칸 (m, 0.5 ~ 4). 학습 맵과 같은 1 m 가 기본 — 먹이 용량이 칸마다 값이라."), ECVF_Default);
	static TAutoConsoleVariable<FString> CVarPer(TEXT("eco.R10Demo.PerSpecies"), TEXT("8,12"),
		TEXT("R10 데모 종마다 '시작 수,상한' (예 8,12)."), ECVF_Default);
	static TAutoConsoleVariable<float> CVarSpeed(TEXT("eco.R10Demo.Speed"), 1.0f, TEXT("R10 데모 빠르기 (1 = 학습 세계 시간 그대로)."), ECVF_Default);
	static TAutoConsoleVariable<int32> CVarSeed(TEXT("eco.R10Demo.Seed"), 1, TEXT("R10 데모 시드 (장면·확률 뽑기)."), ECVF_Default);
	static TAutoConsoleVariable<FString> CVarOnlyMap(TEXT("eco.R10Demo.OnlyMap"), TEXT(""),
		TEXT("R10 데모를 콘솔 값(eco.R10Demo 1)으로 켰을 때 이 맵들(패키지 경로 또는 짧은 이름, 쉼표)에서만 Play 때 켬. 비면 모든 맵. 명령줄·Play 중 직접 친 값은 거르지 않음."),
		ECVF_Default);
	static TAutoConsoleVariable<FString> CVarEnv(TEXT("eco.R10Demo.Env"), TEXT(""),
		TEXT("R10 데모 환경 바꾸기 (시험용, 값이 바뀔 때 한 번): normal · drought(가뭄: 먹이 × 0.2) · winter(겨울: 눈 · 먹이 × 0.35) · hunters(사냥꾼 × 3 — -EcoR10EnvDemo 로 시작했을 때만) · deforest(덤불 · 나무 그늘 · 은신처 0) · plenty(풍년: 먹이 × 3) · peace(사냥꾼 사라짐) · catastrophe(대재앙: 눈 · 먹이 × 0.2 · 숨을 곳 0 · 사냥꾼 × 3 — -EcoR10EnvDemo 로 시작했을 때만) · flood(대홍수: 큰비 · 땅 40 % 잠김 — 낮은 칸부터, 같은 높이면 물가부터) · dryup(강 · 호수 마름: 폭염 · 수면이 깊이 60 번째 백분위만큼 내려감) · quake(지진: 땅 ± 8 m · 바위 벽 3 줄) · storm(폭풍우: 큰비 · 안개 시야 × 0.35 · 물 불어남 · 물살 × 3). 지형 · 날씨 환경은 논리 격자만 바뀜 (언리얼 지형 · 물 표면 모습은 그대로)."),
		ECVF_Default);
	static TAutoConsoleVariable<int32> CVarHide(TEXT("eco.R10Demo.HideOthers"), 1,
		TEXT("R10 데모 동안 맵의 다른 동물 표현 액터를 보이지 않게 (그쪽 시뮬레이션은 그대로)."), ECVF_Default);

	constexpr int64 kStableBase = 9100000000ll;   // 표현 액터 id (팀 개체·R9 데모와 겹치지 않게)
	const FName kRegion(TEXT("R10Demo"));
	constexpr double kDecisionS = EcoR10::kStepS * EcoR10::kDecisionSteps;

	/** 종 id → 표현 BP 경로 후보 · 자리표시 색 · 고기 먹는 몸(먹기 자세만). 그리기 전용 — 행동·규칙에 쓰지 않음. */
	struct FVis
	{
		const char* Id;
		const TCHAR* Paths[2];
		FColor Color;
		bool bMeat;
	};
	const FVis kVis[] = {
		{"deer", {TEXT("/Game/JYU/Creatures/BP_JYU_Deer.BP_JYU_Deer_C"), TEXT("/Game/JYU/Fauna/Deer/BP_Deer.BP_Deer_C")}, FColor(170, 120, 70), false},
		{"wolf", {TEXT("/Game/JYU/Creatures/BP_JYU_Wolf.BP_JYU_Wolf_C"), TEXT("/Game/JYU/Fauna/Wolf/BP_Wolf.BP_Wolf_C")}, FColor(90, 90, 100), true},
		{"boar", {TEXT("/Game/JYU/Fauna/Pig/BP_Pig.BP_Pig_C"), nullptr}, FColor(110, 70, 50), false},
		{"buffalo", {TEXT("/Game/JYU/Fauna/Buffalo/BP_Buffalo.BP_Buffalo_C"), nullptr}, FColor(60, 50, 45), false},
		{"leopard", {TEXT("/Game/JYU/Fauna/Leopard/BP_Leopard.BP_Leopard_C"), nullptr}, FColor(220, 170, 60), true},
		{"fox", {TEXT("/Game/JYU/Fauna/Fox/BP_Fox.BP_Fox_C"), nullptr}, FColor(230, 110, 30), true},
		{"rat", {TEXT("/Game/JYU/Fauna/Rat/BP_Rat.BP_Rat_C"), nullptr}, FColor(120, 110, 100), false},
		{"crow", {TEXT("/Game/JYU/Fauna/Crow/BP_Crow.BP_Crow_C"), nullptr}, FColor(20, 20, 25), true},
		{"ariake_catfish", {TEXT("/Game/JYU/ExpandedFauna/AriakeCatfish/BP_AriakeCatfish.BP_AriakeCatfish_C"), nullptr}, FColor(80, 90, 60), true},
		{"bighorn", {TEXT("/Game/JYU/ExpandedFauna/Bighorn/BP_Bighorn.BP_Bighorn_C"), nullptr}, FColor(160, 140, 110), false},
		{"common_carp", {TEXT("/Game/JYU/ExpandedFauna/CommonCarp/BP_CommonCarp.BP_CommonCarp_C"), nullptr}, FColor(200, 160, 60), false},
		{"golden_eagle", {TEXT("/Game/JYU/ExpandedFauna/GoldenEagle/BP_GoldenEagle.BP_GoldenEagle_C"), nullptr}, FColor(140, 90, 40), true},
		{"horse", {TEXT("/Game/JYU/ExpandedFauna/Horse/BP_Horse.BP_Horse_C"), nullptr}, FColor(130, 80, 50), false},
		{"jackrabbit", {TEXT("/Game/JYU/ExpandedFauna/Jackrabbit/BP_Jackrabbit.BP_Jackrabbit_C"), nullptr}, FColor(190, 170, 140), false},
		{"mink", {TEXT("/Game/JYU/ExpandedFauna/Mink/BP_Mink.BP_Mink_C"), nullptr}, FColor(70, 45, 30), true},
		{"small_fish", {TEXT("/Game/JYU/ExpandedFauna/UnidentifiedFish/BP_UnidentifiedFish.BP_UnidentifiedFish_C"), nullptr}, FColor(150, 170, 190), false},
	};

	const FVis* FindVis(const std::string& Id)
	{
		for (const FVis& V : kVis)
		{
			if (Id == V.Id)
			{
				return &V;
			}
		}
		return nullptr;
	}

	/** 환경 이름 (herbivore_rl/r10/envs.py 와 같음) → 화면 글. */
	const TCHAR* EnvKo(const FString& Env)
	{
		if (Env == TEXT("drought")) return TEXT("가뭄 (먹이 20 %)");
		if (Env == TEXT("winter")) return TEXT("겨울 (눈 · 먹이 35 %)");
		if (Env == TEXT("hunters")) return TEXT("사냥꾼 3 배");
		if (Env == TEXT("deforest")) return TEXT("숲이 사라짐 (숨을 곳 없음)");
		if (Env == TEXT("plenty")) return TEXT("풍년 (먹이 3 배)");
		if (Env == TEXT("peace")) return TEXT("사냥꾼 사라짐");
		if (Env == TEXT("catastrophe")) return TEXT("대재앙 (눈 · 먹이 20 % · 숨을 곳 없음 · 사냥꾼 3 배)");
		if (Env == TEXT("flood")) return TEXT("대홍수 (큰비 · 땅 40 % 잠김)");
		if (Env == TEXT("dryup")) return TEXT("강 · 호수 마름 (폭염 · 깊은 웅덩이만 남음)");
		if (Env == TEXT("quake")) return TEXT("지진 (땅 ± 8 m · 바위 벽 3 줄)");
		if (Env == TEXT("storm")) return TEXT("폭풍우 (큰비 · 짙은 안개 · 물 불어남)");
		return TEXT("평소");
	}

	bool IsEnvName(const FString& Env)
	{
		return Env == TEXT("normal") || Env == TEXT("drought") || Env == TEXT("winter") || Env == TEXT("hunters") || Env == TEXT("deforest")
			|| Env == TEXT("plenty") || Env == TEXT("peace") || Env == TEXT("catastrophe") || Env == TEXT("flood") || Env == TEXT("dryup")
			|| Env == TEXT("quake") || Env == TEXT("storm");
	}

	// ---- 지형 · 날씨 환경 (herbivore_rl/r10/envs.py _flood · _dryup · _quake · _storm 과 같은 규칙). 먹이 층 번호는 mapgen FOOD_KINDS 차례
	//      grass 0 · forbs 1 · browse 2 · wet_meadow 3 · roots 4 · insects 5 · aquatic 6 · drift 7, 층 k 의 칸 c = k × 칸 수 + c.

	/** numpy.percentile (기본 linear) */
	double Percentile(std::vector<double> V, double Q)
	{
		if (V.empty())
		{
			return 0.0;
		}
		std::sort(V.begin(), V.end());
		const double Pos = Q / 100.0 * static_cast<double>(V.size() - 1);
		const size_t Lo = static_cast<size_t>(FMath::FloorToInt(Pos));
		const size_t Hi = FMath::Min(Lo + 1, V.size() - 1);
		return V[Lo] + (V[Hi] - V[Lo]) * (Pos - static_cast<double>(Lo));
	}

	void ZeroFood(EcoR10::FWorld& Wd, int32 Kind, size_t C, size_t NCells)
	{
		const size_t K = static_cast<size_t>(Kind) * NCells + C;
		Wd.GCap[K] = Wd.GRegen[K] = Wd.GDry[K] = 0.0f;
		Wd.GFood[K] = 0.0;
	}

	/** 대홍수 (envs.py _flood): 땅 칸 40 % 가 잠김 — 낮은 칸부터(1 cm 단위), 같은 높이면 물가에 가까운 칸부터(4 이웃 걸음), 그다음 칸 번호.
	 *  수면 = 마지막으로 잠긴 칸 높이 + 0.3 m, 그보다 낮은 물도 그 수면까지. 잠긴 칸의 땅 먹이 · 가림 · 은신처 0, 물먹이 얇게.
	 *  (언리얼 섬의 논리 땅은 거의 평평해서 — 높이 0.00 m 가 96 % — 같은 높이의 순서가 물가 거리로 정해진다) */
	int32 Flood(EcoR10::FWorld& Wd)
	{
		const int32 W = Wd.Mw, H = Wd.Mh;
		const size_t N = static_cast<size_t>(W) * static_cast<size_t>(H);
		std::vector<int32> Dist(N, MAX_int32);
		std::vector<size_t> Front;
		for (size_t c = 0; c < N; ++c)
		{
			if (Wd.GWSys[c])
			{
				Dist[c] = 0;
				Front.push_back(c);
			}
		}
		for (size_t q = 0; q < Front.size(); ++q)
		{
			const size_t c = Front[q];
			const int32 X = static_cast<int32>(c % static_cast<size_t>(W)), Y = static_cast<int32>(c / static_cast<size_t>(W));
			const int32 Nx[4] = {X - 1, X + 1, X, X}, Ny[4] = {Y, Y, Y - 1, Y + 1};
			for (int32 j = 0; j < 4; ++j)
			{
				if (Nx[j] < 0 || Ny[j] < 0 || Nx[j] >= W || Ny[j] >= H)
				{
					continue;
				}
				const size_t Nc = static_cast<size_t>(Ny[j]) * W + Nx[j];
				if (Dist[Nc] == MAX_int32)
				{
					Dist[Nc] = Dist[c] + 1;
					Front.push_back(Nc);
				}
			}
		}
		std::vector<size_t> Land;
		for (size_t c = 0; c < N; ++c)
		{
			if (!Wd.GWSys[c])
			{
				Land.push_back(c);
			}
		}
		std::sort(Land.begin(), Land.end(), [&Wd, &Dist](size_t A, size_t B)
		{
			const int64 Za = FMath::RoundToInt64(Wd.GZ[A] * 100.0), Zb = FMath::RoundToInt64(Wd.GZ[B] * 100.0);
			return Za != Zb ? Za < Zb : Dist[A] != Dist[B] ? Dist[A] < Dist[B] : A < B;
		});
		const size_t Take = static_cast<size_t>(0.4 * static_cast<double>(Land.size()));
		if (Take == 0)
		{
			return 0;
		}
		const double Lvl = Wd.GZ[Land[Take - 1]] + 0.3;
		for (size_t c = 0; c < N; ++c)
		{
			if (Wd.GWSys[c])
			{
				Wd.GSurf0[c] = FMath::Max(Wd.GSurf0[c], Lvl);
			}
		}
		for (size_t i = 0; i < Take; ++i)
		{
			const size_t c = Land[i];
			Wd.GWSys[c] = 1;
			Wd.GSurf0[c] = Lvl;
			Wd.GBed[c] = Wd.GZ[c];
			Wd.GCover[c] = 0.0;
			Wd.GShelter[c] = 0;
			Wd.GCurX[c] = Wd.GCurY[c] = 0.0;
			for (int32 k = 0; k <= 4; ++k)
			{
				ZeroFood(Wd, k, c, N);
			}
			const size_t A = 6 * N + c;   // aquatic: mapgen AQUATIC_FLOOR 0.3 × 용량 0.8 · 재생 0.002 (언리얼 맵은 풍부함 1)
			Wd.GCap[A] = FMath::Max(Wd.GCap[A], 0.3f * 0.8f);
			Wd.GRegen[A] = FMath::Max(Wd.GRegen[A], 0.002f);
			Wd.GFood[A] = FMath::Max(Wd.GFood[A], 0.5 * static_cast<double>(Wd.GCap[A]));
		}
		return static_cast<int32>(Take);
	}

	/** 강 · 호수 마름: 수면이 물 칸 깊이의 60 번째 백분위만큼 내려감 — 0.05 m 이하로 남으면 마른 땅(물먹이 0). 젖은 풀밭 × 0.2 · 수위 출렁임 × 0.25 */
	int32 Dryup(EcoR10::FWorld& Wd)
	{
		const size_t N = static_cast<size_t>(Wd.Mw) * static_cast<size_t>(Wd.Mh);
		for (size_t c = 0; c < N; ++c)
		{
			const size_t K = 3 * N + c;
			Wd.GCap[K] *= 0.2f;
			Wd.GRegen[K] *= 0.2f;
			Wd.GDry[K] *= 0.2f;
			Wd.GFood[K] *= 0.2;
		}
		std::vector<double> Depth;
		for (size_t c = 0; c < N; ++c)
		{
			if (Wd.GWSys[c])
			{
				Depth.push_back(Wd.GSurf0[c] - Wd.GBed[c]);
			}
		}
		if (Depth.empty())
		{
			return 0;
		}
		const double Drop = Percentile(Depth, 60.0);
		int32 Gone = 0;
		for (size_t c = 0; c < N; ++c)
		{
			if (!Wd.GWSys[c])
			{
				continue;
			}
			Wd.GSurf0[c] -= Drop;
			if (Wd.GSurf0[c] - Wd.GBed[c] > 0.05)
			{
				continue;
			}
			++Gone;
			Wd.GWSys[c] = 0;
			Wd.GSurf0[c] = Wd.GZ[c] - 1.0;
			Wd.GCurX[c] = Wd.GCurY[c] = 0.0;
			ZeroFood(Wd, 6, c, N);
			ZeroFood(Wd, 7, c, N);
		}
		Wd.Water.AmpM *= 0.25;
		return Gone;
	}

	/** mapgen.noise 꼴: 거친 격자 [-1, 1] 를 쌍선형으로 늘려 여러 겹 (난수는 언리얼 FRandomStream — 파이썬과 값은 다르고 꼴만 같음) */
	std::vector<double> ValueNoise(FRandomStream& Rs, int32 H, int32 W, int32 Octaves, double BaseCells)
	{
		std::vector<double> Out(static_cast<size_t>(H) * W, 0.0);
		double Amp = 1.0, Tot = 0.0;
		for (int32 o = 0; o < Octaves; ++o)
		{
			const double Cells = BaseCells / static_cast<double>(1 << o);
			const int32 Gh = FMath::Max(2, FMath::CeilToInt(H / Cells) + 1);
			const int32 Gw = FMath::Max(2, FMath::CeilToInt(W / Cells) + 1);
			std::vector<double> G(static_cast<size_t>(Gh) * Gw);
			for (double& V : G)
			{
				V = Rs.FRandRange(-1.0f, 1.0f);
			}
			for (int32 y = 0; y < H; ++y)
			{
				const double Ys = H > 1 ? y * static_cast<double>(Gh - 1) / (H - 1) : 0.0;
				const int32 Y0 = FMath::FloorToInt(Ys);
				const int32 Y1 = FMath::Min(Y0 + 1, Gh - 1);
				const double Fy = Ys - Y0;
				for (int32 x = 0; x < W; ++x)
				{
					const double Xs = W > 1 ? x * static_cast<double>(Gw - 1) / (W - 1) : 0.0;
					const int32 X0 = FMath::FloorToInt(Xs);
					const int32 X1 = FMath::Min(X0 + 1, Gw - 1);
					const double Fx = Xs - X0;
					const double A = G[static_cast<size_t>(Y0) * Gw + X0] * (1 - Fx) + G[static_cast<size_t>(Y0) * Gw + X1] * Fx;
					const double B = G[static_cast<size_t>(Y1) * Gw + X0] * (1 - Fx) + G[static_cast<size_t>(Y1) * Gw + X1] * Fx;
					Out[static_cast<size_t>(y) * W + x] += Amp * (A * (1 - Fy) + B * Fy);
				}
			}
			Tot += Amp;
			Amp *= 0.5;
		}
		for (double& V : Out)
		{
			V /= Tot;
		}
		return Out;
	}

	/** 지진: 땅 칸이 ± 8 m(노이즈 바탕 15 m) 솟고 꺼짐 + 가장자리에서 가장자리로 바위 벽 3 줄(반폭 1 m, 줄마다 틈 2 곳 반폭 3 m) — 막힘 · 가림 1 · 먹이 0 */
	int32 Quake(EcoR10::FWorld& Wd, int32 Seed)
	{
		const int32 H = Wd.Mh, W = Wd.Mw;
		const size_t N = static_cast<size_t>(W) * static_cast<size_t>(H);
		const double Cm = Wd.CellM;
		FRandomStream Rs(Seed * 7919 + 0x5210E0A);
		const std::vector<double> Heave = ValueNoise(Rs, H, W, 3, 15.0 / Cm);
		for (size_t c = 0; c < N; ++c)
		{
			if (!Wd.GWSys[c])
			{
				Wd.GZ[c] += 8.0 * Heave[c];
			}
		}
		const double Wm = W * Cm, Hm = H * Cm;
		auto EdgePoint = [&Rs, Wm, Hm](int32& Side) -> FVector2D
		{
			Side = Rs.RandRange(0, 3);
			const double U = Rs.FRandRange(0.1f, 0.9f);
			return Side == 0 ? FVector2D(U * Wm, 0.0) : Side == 1 ? FVector2D(U * Wm, Hm) : Side == 2 ? FVector2D(0.0, U * Hm) : FVector2D(Wm, U * Hm);
		};
		int32 WallCells = 0;
		for (int32 l = 0; l < 3; ++l)
		{
			int32 S0 = 0, S1 = 0;
			const FVector2D P0 = EdgePoint(S0);
			FVector2D P1 = EdgePoint(S1);
			while (S1 == S0)
			{
				P1 = EdgePoint(S1);
			}
			const FVector2D D = P1 - P0;
			const double Ln2 = FMath::Max(D.SizeSquared(), 1e-9);
			const double Ln = FMath::Sqrt(Ln2);
			const double G0 = Rs.FRandRange(0.15f, 0.85f), G1 = Rs.FRandRange(0.15f, 0.85f);
			for (int32 y = 0; y < H; ++y)
			{
				for (int32 x = 0; x < W; ++x)
				{
					const size_t c = static_cast<size_t>(y) * W + x;
					if (Wd.GWSys[c] || Wd.GBlock[c])
					{
						continue;
					}
					const FVector2D Pc((x + 0.5) * Cm, (y + 0.5) * Cm);
					const double T = FMath::Clamp(FVector2D::DotProduct(Pc - P0, D) / Ln2, 0.0, 1.0);
					if (FVector2D::Distance(Pc, P0 + T * D) > 1.0 || FMath::Abs(T - G0) * Ln <= 3.0 || FMath::Abs(T - G1) * Ln <= 3.0)
					{
						continue;
					}
					++WallCells;
					Wd.GBlock[c] = 1;
					Wd.GCover[c] = 1.0;
					Wd.GShelter[c] = 0;
					for (int32 k = 0; k < EcoR10::kNumFoods; ++k)
					{
						ZeroFood(Wd, k, c, N);
					}
				}
			}
		}
		return WallCells;
	}

	/** 폭풍우: 비 수위 오름 ≥ 0.8 m · 물살 × 3 (물이 있을 때) + 비 올 때 시야 × 0.35 (평소 0.9) */
	void Storm(EcoR10::FWorld& Wd)
	{
		const size_t N = static_cast<size_t>(Wd.Mw) * static_cast<size_t>(Wd.Mh);
		bool bWater = false;
		for (size_t c = 0; c < N && !bWater; ++c)
		{
			bWater = Wd.GWSys[c] != 0;
		}
		if (bWater)
		{
			Wd.Water.RainRiseM = FMath::Max(Wd.Water.RainRiseM, 0.8);
			for (size_t c = 0; c < N; ++c)
			{
				Wd.GCurX[c] *= 3.0;
				Wd.GCurY[c] *= 3.0;
			}
		}
		Wd.Rules.RainSight = 0.35;
	}

	const TCHAR* ActionName(int32 A)
	{
		if (A == EcoR10::ActEat) return TEXT("먹기");
		if (A >= EcoR10::ActSlow0 && A < EcoR10::ActSlow0 + 8) return TEXT("걷기");
		if (A >= EcoR10::ActFast0 && A < EcoR10::ActFast0 + 8) return TEXT("뛰기");
		if (A == EcoR10::ActHide) return TEXT("숨기");
		if (A == EcoR10::ActWatch) return TEXT("지켜보기");
		if (A == EcoR10::ActUp) return TEXT("오르기");
		if (A == EcoR10::ActDown) return TEXT("내리기");
		if (A == EcoR10::ActDive) return TEXT("급강하");
		if (A == EcoR10::ActBurst) return TEXT("덮치기");
		return TEXT("?");
	}

	/** 'a,b' → 두 수. */
	bool ParsePair(const FString& Text, int32& A, int32& B)
	{
		TArray<FString> Parts;
		Text.ParseIntoArray(Parts, TEXT(","), true);
		if (Parts.Num() != 2 || !Parts[0].IsNumeric() || !Parts[1].IsNumeric())
		{
			return false;
		}
		A = FCString::Atoi(*Parts[0]);
		B = FCString::Atoi(*Parts[1]);
		return true;
	}

	bool AnyWord(const FString& Lower, std::initializer_list<const TCHAR*> Words)
	{
		for (const TCHAR* W : Words)
		{
			if (Lower.Contains(W))
			{
				return true;
			}
		}
		return false;
	}
}

/** 몸 하나 (uid 별). */
struct FEcoR10Body
{
	TWeakObjectPtr<AEcoCreatureRepresentationActor> Rep;
	TWeakObjectPtr<AActor> Ball;    // BP 가 없는 종의 자리표시
	int32 Species = -1;
	int64 Sequence = 0;
	bool bDead = false;
	double DeadAt = 0.0;
	double RemoveAt = -1.0;
	FVector Corpse = FVector::ZeroVector;
	float CorpseYaw = 0.0f;
	double AttackUntil = -1.0;
	bool bSnap = true;
	bool bSeen = false;
};

struct FEcoR10DemoState
{
	// 설정
	bool bWanted = false;
	bool bFromCmd = false;
	FString OnlyMap;
	FString Dir;
	int32 AreaM = 300;
	double CellM = 1.0;
	int32 Start = 8, Cap = 12;
	uint64 Seed = 1;
	bool bHasAt = false;
	FVector2D AtM = FVector2D::ZeroVector;
	FString CaptureDir;
	float CaptureFps = 10.0f, CaptureSeconds = 0.0f;
	float ExitAfter = 0.0f;
	double ExitAtSim = 0.0;   // -EcoR10ExitAtSim=<시뮬 초> : 그 시뮬 시각에 끝냄 (실제 초가 아니라 — 판끼리 같은 길이로 견줄 때)
	float CamCycle = 0.0f;
	FString CamSpeciesId;   // -EcoR10CamSpecies=<종> : 처음 따라갈 종 (촬영용)
	bool bCamBySize = false; // -EcoR10CamBySize : 카메라 거리 · 높이를 따라가는 몸 크기(반지름)에 맞춤 (쥐 · 물고기도 보이게)
	bool bCamHungry = false; // -EcoR10CamHungry : 녹화를 시작할 때 따라갈 종에서 기운이 가장 낮은 개체로 바꿈 (촬영용)
	bool bCamActive = false; // -EcoR10CamActive : 종을 바꿀 때 그 종에서 지금 가장 빨리 움직이는 개체를 따라감 (촬영용)
	// 환경 바뀜 · 두뇌 바꿔 끼우기 (11-30 적응 시연 — 환경 이름 · 값은 herbivore_rl/r10/envs.py 와 같음)
	bool bEnvDemo = false;      // -EcoR10EnvDemo (또는 -EcoR10EnvAt=) : 사냥꾼 종 칸을 3 배로 잡아 둠 (상한은 평소 그대로 — 'hunters' 때 채움)
	bool bAdapt = true;         // -EcoR10Adapt=0 : 환경이 바뀐 걸 알아채도 두뇌를 그대로 둠 (비교 판)
	TArray<TPair<double, FString>> EnvAt;   // -EcoR10EnvAt=<시뮬 초>,<환경>[;<시뮬 초>,<환경>...] : 그 시뮬 시각마다 환경을 바꿈 (재기 · 촬영)
	int32 EnvAtNext = 0;
	double CaptureAtSim = -1.0;   // -EcoR10CaptureAtSim=<시뮬 초> : 녹화를 그 시뮬 시각에 시작 (두 판의 프레임을 같은 시각에 맞춤)
	int64 CamUidWant = 0;         // -EcoR10CamUid=<uid> : 이 개체를 따라감 (녹화 전부터 — 카메라가 미리 가 있게)
	bool bHungryPicked = false;

	enum class EPhase : uint8 { Off, Waiting, Running, Failed };
	EPhase Phase = EPhase::Off;
	double PhaseSince = 0.0;
	double NextScanAt = 0.0;
	int32 ScanTries = 0;
	FString Why;

	// 자리: 코어 (0, 0) = 언리얼 (X0, Y0) cm, 코어 높이 0 = 언리얼 Z0 cm. 코어 x → 언리얼 X, 코어 y → 언리얼 Y (뒤집지 않음 — 거울 세계도
	// 학습 맵 분포 안이고, 감각·물리는 코어 좌표 안에서 일관된다. 화면 yaw = atan2(hy, hx))
	FVector Center = FVector::ZeroVector;
	FString CenterLabel;
	double X0 = 0.0, Y0 = 0.0, Z0 = 0.0;
	TArray<ALandscapeProxy*> Lands;

	// 코어
	EcoR10::FWorld World;
	std::vector<EcoR10::FSpecies> Species;
	std::vector<EcoR10::FBrain> Brains;
	std::vector<const EcoR10::FBrain*> BrainBySpecies;
	std::vector<float> Obs;
	std::vector<int> Actions;
	std::vector<double> PX, PY, PZ, PHx, PHy;
	std::vector<int64_t> PUid;
	std::vector<uint8_t> PAlive;
	std::vector<double> PE;       // 앞 결정의 기운 (녹화 기록: 지금 먹는 중 = 기운이 오른 개체)
	double Acc = 0.0;
	int64 Decisions = 0;
	double RunningSince = 0.0;
	double NextLogAt = 30.0;
	FString MapLine, BrainLine, BodyLine;

	// 환경 · 감지기 · 두뇌 묶음 (적응 시연)
	FString EnvNow = TEXT("normal");      // 세계에 걸린 환경
	FString EnvCVarSeen;                  // eco.R10Demo.Env 마지막으로 본 값
	FString Sensed = TEXT("normal");      // 감지기가 세계(먹이 용량 · 산 사냥꾼 · 눈)를 보고 읽은 환경
	int32 SensedFor = 0;                  // 같은 값이 이어진 결정 수
	FString BrainSet = TEXT("normal");    // 지금 끼운 두뇌 묶음 (normal = S.Dir, 그 밖 = S.Dir/env/<이름>)
	double EnvChangedAtS = -1.0, SwapAtS = -1.0;   // 시뮬 초
	FString Notice;
	double NoticeUntil = 0.0;             // 화면 시각
	TArray<FString> SwapSpecies;
	FDateTime BrainStamp;                 // 지금 끼운 환경 두뇌 파일 가운데 가장 새 시각 (폴더 감시: 더 새 파일이 오면 다시 끼움)
	double NextWatchAt = 0.0;             // 화면 시각
	int32 SwapCount = 0;
	std::vector<EcoR10::FBrain> BaseBrains;           // 평소 두뇌 (되돌릴 때 · 환경 두뇌가 없는 종)
	std::vector<uint8_t> BaseHas;
	std::vector<float> BaseCap, BaseRegen, BaseDry;   // 처음 먹이 층 (가뭄 · 겨울을 걷을 때)
	double BaseCapSum = 0.0;
	double BaseRain = 0.0, BaseSnow = 0.0, BaseTemp = 0.5;
	std::vector<int> BaseCapOf;                        // 평소 종마다 상한
	std::vector<uint8_t> IsHunter;                     // 고기를 먹고 물 수 있는 몸 (envs.py is_hunter)
	double FoodRatio = 1.0, HunterRatio = 1.0;         // 감지기가 읽은 값 (화면 · 기록)
	std::vector<double> BaseCover;                     // 처음 덤불 · 그늘 층 (숲이 사라짐을 걷을 때)
	std::vector<uint8_t> BaseShelter, BaseCanopy;
	double BaseCoverSum = 0.0, CoverRatio = 1.0;
	std::vector<double> BaseGZ, BaseBed, BaseSurf0, BaseCurX, BaseCurY;   // 처음 지형 (홍수 · 마름 · 지진 · 폭풍우를 걷을 때)
	std::vector<uint8_t> BaseWSys, BaseBlock;
	EcoR10::FWaterCycle BaseWater;
	double BaseRainSight = 0.9;
	int32 BaseWaterCells = 0, BaseBlockCells = 0;
	double WaterRatio = 1.0;                           // 감지기: 물 칸 수 / 처음
	int32 ExtraBlock = 0;                              // 감지기: 처음보다 늘어난 막힘 칸

	// 집계 (종별)
	TArray<int32> Births, Bites, DeathBy[4];   // 원인 1 물림 · 2 굶음 · 3 물·숨 · 0 그 밖 (코어 Cause 번호 — EcoR10Core.h)

	// 몸
	TMap<int64, FEcoR10Body> Bodies;
	TArray<TWeakObjectPtr<AActor>> Hidden;
	double NextHideAt = 0.0;

	// 카메라
	int32 CamSpecies = -1;
	int64 CamUid = 0;
	double CamLostAt = -1.0;
	bool bTop = false;
	bool bFree = false;
	bool bShowText = true;
	double Zoom = 1.0;
	FVector CamFocus = FVector::ZeroVector;
	double CamYaw = 0.0;
	double NextCycleAt = 0.0;

	// 녹화
	double CaptureClock = -1.0;
	int32 CaptureFrames = 0;
	bool bCaptureDone = false;
	int32 QuitCountdown = -1;
	bool bShaderWaitLogged = false;
	// 녹화 기록: 녹화 폴더의 frames.csv 에 프레임마다 따라가는 개체의 행동 · 기운 · 사건 (영상 자막용, 화면 · 세계에는 영향 없음)
	FString CaptureCsv;
	TArray<int64> DiagUid;      // 녹화 점검: 종마다 한 마리 — 뼈 자세가 프레임마다 바뀌는지 센다
	TArray<double> DiagSig;
	TArray<int32> DiagChg, DiagMov;
	int32 SubjAct = -1, SubjEat = 0, SubjBit = 0, SubjGotBit = 0, SubjDied = 0;   // 앞 프레임 뒤로 · SubjDied = 죽음 원인(ECause)
	int32 SubjOther = -1;   // 그 사건의 상대 종 번호 (물린 쪽 · 문 쪽 · 죽인 쪽)

	FDelegateHandle DrawHandle;
};

// -----------------------------------------------------------------------------
// 만들기·켜기
// -----------------------------------------------------------------------------

bool UEcoR10DemoSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (IsRunningDedicatedServer() || IsRunningClientOnly() || GIsAutomationTesting)
	{
		return false;
	}
	return Super::ShouldCreateSubsystem(Outer);
}

bool UEcoR10DemoSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UEcoR10DemoSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEcoR10DemoSubsystem, STATGROUP_Tickables);
}

static void ResolveR10DemoSettings(FEcoR10DemoState& S)
{
	using namespace EcoR10DemoImpl;
	const TCHAR* Cmd = FCommandLine::Get();
	FString Dir;
	S.bFromCmd = false;
	if (FParse::Value(Cmd, TEXT("-EcoR10Demo="), Dir))
	{
		S.bFromCmd = true;
	}
	else if (FParse::Param(Cmd, TEXT("EcoR10Demo")))
	{
		S.bFromCmd = true;
	}
	S.bWanted = S.bFromCmd || CVarDemo.GetValueOnGameThread() != 0;
	S.OnlyMap = CVarOnlyMap.GetValueOnGameThread().TrimStartAndEnd();
	if (Dir.IsEmpty())
	{
		Dir = CVarDir.GetValueOnGameThread();
	}
	if (Dir.IsEmpty())
	{
		Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("R10Demo"));
	}
	S.Dir = FPaths::ConvertRelativePathToFull(Dir);
	S.AreaM = FMath::Clamp(CVarArea.GetValueOnGameThread(), 60, 1000);
	int32 Area = 0;
	if (FParse::Value(Cmd, TEXT("-EcoR10Area="), Area))
	{
		S.AreaM = FMath::Clamp(Area, 60, 1000);
	}
	S.CellM = FMath::Clamp(static_cast<double>(CVarCell.GetValueOnGameThread()), 0.5, 4.0);
	int32 A = 8, B = 12;
	FString Per = CVarPer.GetValueOnGameThread();
	FParse::Value(Cmd, TEXT("-EcoR10Per="), Per);
	if (ParsePair(Per, A, B))
	{
		S.Start = FMath::Clamp(A, 0, 60);
		S.Cap = FMath::Clamp(FMath::Max(A, B), 1, 80);
	}
	int32 Seed = CVarSeed.GetValueOnGameThread();
	FParse::Value(Cmd, TEXT("-EcoR10Seed="), Seed);
	S.Seed = static_cast<uint64>(FMath::Max(Seed, 0));
	FString At;
	S.bHasAt = false;
	if (FParse::Value(Cmd, TEXT("-EcoR10DemoAt="), At, /*bShouldStopOnSeparator*/ false))   // 'x,y' — 쉼표에서 끊지 않게 (11-30 고침)
	{
		TArray<FString> P;
		At.ParseIntoArray(P, TEXT(","), true);
		if (P.Num() == 2)
		{
			S.AtM = FVector2D(FCString::Atod(*P[0]), FCString::Atod(*P[1]));
			S.bHasAt = true;
		}
	}
	FString Cap;
	if (FParse::Value(Cmd, TEXT("-EcoR10Capture="), Cap, /*bShouldStopOnSeparator*/ false))
	{
		TArray<FString> P;
		Cap.ParseIntoArray(P, TEXT(","), true);
		if (P.Num() >= 1)
		{
			S.CaptureDir = P[0];
		}
		if (P.Num() >= 2)
		{
			S.CaptureFps = FMath::Clamp(static_cast<float>(FCString::Atod(*P[1])), 1.0f, 60.0f);
		}
		if (P.Num() >= 3)
		{
			S.CaptureSeconds = FMath::Clamp(static_cast<float>(FCString::Atod(*P[2])), 0.5f, 600.0f);
		}
	}
	FParse::Value(Cmd, TEXT("-EcoR10ExitAfter="), S.ExitAfter);
	FParse::Value(Cmd, TEXT("-EcoR10ExitAtSim="), S.ExitAtSim);
	FParse::Value(Cmd, TEXT("-EcoR10CamCycle="), S.CamCycle);
	// 촬영용: 글 끄기 · 카메라 거리 · 처음 따라갈 종 (H · - = · N/P 키와 같은 일)
	if (FParse::Param(Cmd, TEXT("EcoR10NoText")))
	{
		S.bShowText = false;
	}
	double Zoom = 0.0;
	if (FParse::Value(Cmd, TEXT("-EcoR10Zoom="), Zoom) && Zoom > 0.0)
	{
		S.Zoom = FMath::Clamp(Zoom, 0.3, 6.0);
	}
	FParse::Value(Cmd, TEXT("-EcoR10CamSpecies="), S.CamSpeciesId);
	S.bCamBySize = FParse::Param(Cmd, TEXT("EcoR10CamBySize"));
	S.bCamHungry = FParse::Param(Cmd, TEXT("EcoR10CamHungry"));
	S.bCamActive = FParse::Param(Cmd, TEXT("EcoR10CamActive"));
	S.bEnvDemo = FParse::Param(Cmd, TEXT("EcoR10EnvDemo"));
	FString EnvAt;
	S.EnvAt.Reset();
	if (FParse::Value(Cmd, TEXT("-EcoR10EnvAt="), EnvAt, /*bShouldStopOnSeparator*/ false))
	{
		TArray<FString> Items;
		EnvAt.TrimStartAndEnd().ParseIntoArray(Items, TEXT(";"), true);
		for (const FString& It : Items)
		{
			TArray<FString> P;
			It.TrimStartAndEnd().ParseIntoArray(P, TEXT(","), true);
			if (P.Num() == 2 && IsEnvName(P[1].TrimStartAndEnd().ToLower()))
			{
				S.EnvAt.Add(TPair<double, FString>(FMath::Max(0.0, FCString::Atod(*P[0])), P[1].TrimStartAndEnd().ToLower()));
				S.bEnvDemo = true;
			}
		}
		S.EnvAt.Sort([](const TPair<double, FString>& A, const TPair<double, FString>& B) { return A.Key < B.Key; });
	}
	FParse::Value(Cmd, TEXT("-EcoR10CaptureAtSim="), S.CaptureAtSim);
	FParse::Value(Cmd, TEXT("-EcoR10CamUid="), S.CamUidWant);
	int32 Adapt = 1;
	if (FParse::Value(Cmd, TEXT("-EcoR10Adapt="), Adapt))
	{
		S.bAdapt = Adapt != 0;
	}
}

// eco.R10Demo.OnlyMap 안의 맵인가 (R9 eco.R9Demo.OnlyMap 과 같은 꼴: '/Game/X/LV' · '/Game/X/LV.LV' · 'LV').
static bool R10MapAllowed(const FString& OnlyMap, const UWorld* W)
{
	if (OnlyMap.IsEmpty() || !W || !W->GetPackage())
	{
		return true;
	}
	const FString Pkg = UWorld::RemovePIEPrefix(W->GetPackage()->GetName());
	const FString Short = FPackageName::GetShortName(Pkg);
	FString List = OnlyMap;
	List.ReplaceInline(TEXT(";"), TEXT(","));
	TArray<FString> Items;
	List.ParseIntoArray(Items, TEXT(","), true);
	for (FString Item : Items)
	{
		Item.TrimStartAndEndInline();
		Item.TrimQuotesInline();
		if (Item.IsEmpty())
		{
			continue;
		}
		const FString ItemPkg = Item.StartsWith(TEXT("/")) ? FPackageName::ObjectPathToPackageName(Item) : Item;
		if (ItemPkg.Equals(Pkg, ESearchCase::IgnoreCase) || ItemPkg.Equals(Short, ESearchCase::IgnoreCase))
		{
			return true;
		}
	}
	return false;
}

static void ApplyR10MapFilter(FEcoR10DemoState& S, const UWorld* W)
{
	// 엔진 맵(/Engine/Maps/Entry 등)에서는 켜지 않음 — 창 없는 녹화가 빈 맵으로 시작해 모듈을 먼저 올린 뒤 섬 맵을 여는 길
	if (S.bWanted && W && W->GetPackage() && W->GetPackage()->GetName().StartsWith(TEXT("/Engine/")))
	{
		S.bWanted = false;
		return;
	}
	if (S.bWanted && !S.bFromCmd && !R10MapAllowed(S.OnlyMap, W))
	{
		S.bWanted = false;
		UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] 이 맵은 eco.R10Demo.OnlyMap(%s) 밖 — 켜지 않음 (Play 중 콘솔 eco.R10Demo 1 로 켤 수 있음)"), *S.OnlyMap);
	}
}

void UEcoR10DemoSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	State = MakeShared<FEcoR10DemoState>();
	ResolveR10DemoSettings(*State);
	ApplyR10MapFilter(*State, GetWorld());
	State->DrawHandle = UDebugDrawService::Register(TEXT("Game"), FDebugDrawDelegate::CreateUObject(this, &UEcoR10DemoSubsystem::DrawOverlay));
	if (State->bWanted)
	{
		// R9 데모가 같은 실행에서 켜지지 않게 (R9 는 Play 시작 때 콘솔 값을 다시 읽는다 — 코드로 0, 저장하지 않음)
		if (IConsoleVariable* R9 = IConsoleManager::Get().FindConsoleVariable(TEXT("eco.R9Demo")))
		{
			if (R9->GetInt() != 0)
			{
				R9->Set(0, ECVF_SetByCode);
				UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] R10 데모를 켜서 이 실행의 R9 데모(eco.R9Demo)를 끔 (저장 안 함)"));
			}
		}
	}
}

void UEcoR10DemoSubsystem::Deinitialize()
{
	if (State)
	{
		if (State->DrawHandle.IsValid())
		{
			UDebugDrawService::Unregister(State->DrawHandle);
		}
		Teardown(false);
	}
	State.Reset();
	Super::Deinitialize();
}

void UEcoR10DemoSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!State)
	{
		return;
	}
	ResolveR10DemoSettings(*State);
	ApplyR10MapFilter(*State, &InWorld);
	if (State->bWanted)
	{
		StartDemo(TEXT("Play 시작"));
	}
}

void UEcoR10DemoSubsystem::OnCVarChanged(IConsoleVariable* Var)
{
	if (!GEngine)
	{
		return;
	}
	for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
	{
		UWorld* W = Ctx.World();
		if (!W || (W->WorldType != EWorldType::Game && W->WorldType != EWorldType::PIE) || W->bIsTearingDown || !W->HasBegunPlay())
		{
			continue;
		}
		if (UEcoR10DemoSubsystem* Sub = W->GetSubsystem<UEcoR10DemoSubsystem>())
		{
			if (Var && Var->GetInt() != 0)
			{
				if (IConsoleVariable* R9 = IConsoleManager::Get().FindConsoleVariable(TEXT("eco.R9Demo")))
				{
					if (R9->GetInt() != 0)
					{
						R9->Set(0, ECVF_SetByCode);   // R9 데모 멈춤 (R9 콜백이 그 월드에서 끈다)
					}
				}
				Sub->StartDemo(TEXT("콘솔 eco.R10Demo 1"));
			}
			else
			{
				Sub->StopDemo(TEXT("콘솔 eco.R10Demo 0"));
			}
		}
	}
}

void UEcoR10DemoSubsystem::StartDemo(const TCHAR* Why)
{
	if (!State || State->Phase == FEcoR10DemoState::EPhase::Waiting || State->Phase == FEcoR10DemoState::EPhase::Running)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const ENetMode Net = World->GetNetMode();
	if (Net == NM_Client || Net == NM_DedicatedServer)
	{
		UE_LOG(LogEcoR10Demo, Warning, TEXT("[EcoR10Demo] 거부 — 서버·단독에서만 돈다"));
		State->Phase = FEcoR10DemoState::EPhase::Failed;
		return;
	}
	ResolveR10DemoSettings(*State);
	FString Err;
	if (!LoadInputs(Err))
	{
		Fail(Err);
		return;
	}
	State->Phase = FEcoR10DemoState::EPhase::Waiting;
	State->PhaseSince = World->GetTimeSeconds();
	State->NextScanAt = State->PhaseSince + 2.0;   // 지형·물 몸체·나무가 불릴 시간
	State->ScanTries = 0;
	UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] 시작 (%s) — 두뇌 폴더 %s · 영역 %d m · 칸 %.1f m · 종마다 %d (상한 %d) · 시드 %llu"), Why, *State->Dir,
		   State->AreaM, State->CellM, State->Start, State->Cap, static_cast<unsigned long long>(State->Seed));
}

void UEcoR10DemoSubsystem::StopDemo(const TCHAR* Why)
{
	if (!State || State->Phase == FEcoR10DemoState::EPhase::Off)
	{
		return;
	}
	UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] 멈춤 (%s)"), Why);
	Teardown(true);
}

void UEcoR10DemoSubsystem::Fail(const FString& Why)
{
	State->Phase = FEcoR10DemoState::EPhase::Failed;
	State->Why = Why;
	UE_LOG(LogEcoR10Demo, Error, TEXT("[EcoR10Demo] 실패 — %s"), *Why);
	if (State->ExitAfter > 0.0f || State->ExitAtSim > 0.0 || !State->CaptureDir.IsEmpty())
	{
		FPlatformMisc::RequestExit(false, TEXT("EcoR10Demo"));
	}
}

void UEcoR10DemoSubsystem::Teardown(bool bRestoreView)
{
	if (!State)
	{
		return;
	}
	FEcoR10DemoState& S = *State;
	for (AActor* A : SpawnedActors)
	{
		if (IsValid(A))
		{
			A->Destroy();
		}
	}
	SpawnedActors.Reset();
	for (TPair<int64, FEcoR10Body>& P : S.Bodies)
	{
		if (AActor* A = P.Value.Rep.Get())
		{
			A->Destroy();
		}
		if (AActor* A = P.Value.Ball.Get())
		{
			A->Destroy();
		}
	}
	S.Bodies.Reset();
	for (const TWeakObjectPtr<AActor>& H : S.Hidden)
	{
		if (AActor* A = H.Get())
		{
			A->SetActorHiddenInGame(false);
		}
	}
	S.Hidden.Reset();
	if (bRestoreView)
	{
		if (UWorld* W = GetWorld())
		{
			if (APlayerController* PC = W->GetFirstPlayerController())
			{
				if (APawn* Pawn = PC->GetPawn())
				{
					PC->SetViewTarget(Pawn);
				}
			}
		}
	}
	if (IsValid(Camera))
	{
		Camera->Destroy();
	}
	Camera = nullptr;
	S.Phase = FEcoR10DemoState::EPhase::Off;
}

bool UEcoR10DemoSubsystem::IsRunning() const
{
	return State && State->Phase == FEcoR10DemoState::EPhase::Running;
}

int32 UEcoR10DemoSubsystem::NumAlive() const
{
	if (!IsRunning())
	{
		return 0;
	}
	int32 N = 0;
	for (uint8 A : State->World.Alive)
	{
		N += A ? 1 : 0;
	}
	return N;
}

int64 UEcoR10DemoSubsystem::NumDecisions() const
{
	return State ? State->Decisions : 0;
}

int32 UEcoR10DemoSubsystem::NumSpecies() const
{
	return State ? static_cast<int32>(State->Species.size()) : 0;
}

// -----------------------------------------------------------------------------
// 입력: species.txt · <종>.r10brain
// -----------------------------------------------------------------------------

bool UEcoR10DemoSubsystem::LoadInputs(FString& OutError)
{
	FEcoR10DemoState& S = *State;
	FString Text;
	const FString SpeciesPath = FPaths::Combine(S.Dir, TEXT("species.txt"));
	if (!FFileHelper::LoadFileToString(Text, *SpeciesPath))
	{
		OutError = FString::Printf(TEXT("종 표 %s 를 못 읽음 — herbivore_rl/results/v3/r10/export_r10.py 로 만든다"), *SpeciesPath);
		return false;
	}
	std::string Err;
	S.Species.clear();
	const FTCHARToUTF8 Utf8(*Text);
	if (!EcoR10::LoadSpeciesTable(std::string(Utf8.Get(), Utf8.Length()), S.Species, &Err) || S.Species.empty())
	{
		OutError = FString::Printf(TEXT("종 표 %s 읽기 실패: %s"), *SpeciesPath, UTF8_TO_TCHAR(Err.c_str()));
		return false;
	}
	const int32 NS = static_cast<int32>(S.Species.size());
	S.Brains.clear();
	S.Brains.resize(static_cast<size_t>(NS));
	S.BrainBySpecies.assign(static_cast<size_t>(NS), nullptr);
	TArray<FString> Have, Rule;
	for (int32 k = 0; k < NS; ++k)
	{
		const FString Id = UTF8_TO_TCHAR(S.Species[static_cast<size_t>(k)].Id.c_str());
		TArray<uint8> Bytes;
		bool bRead = false;
		for (const FString& P : {FPaths::Combine(S.Dir, Id + TEXT(".r10brain")), FPaths::Combine(S.Dir, TEXT("brains"), Id + TEXT(".r10brain"))})
		{
			if (FFileHelper::LoadFileToArray(Bytes, *P, FILEREAD_Silent))
			{
				bRead = true;
				break;
			}
		}
		if (!bRead)
		{
			Rule.Add(Id);
			continue;
		}
		std::string BErr;
		if (!EcoR10::LoadBrain(Bytes.GetData(), static_cast<size_t>(Bytes.Num()), S.Brains[static_cast<size_t>(k)], &BErr))
		{
			UE_LOG(LogEcoR10Demo, Warning, TEXT("[EcoR10Demo] %s 두뇌 거부 (%s) — 규칙 두뇌로"), *Id, UTF8_TO_TCHAR(BErr.c_str()));
			Rule.Add(Id);
			continue;
		}
		S.BrainBySpecies[static_cast<size_t>(k)] = &S.Brains[static_cast<size_t>(k)];
		Have.Add(Id);
	}
	S.BaseBrains = S.Brains;
	S.BaseHas.assign(static_cast<size_t>(NS), 0);
	for (int32 k = 0; k < NS; ++k)
	{
		S.BaseHas[static_cast<size_t>(k)] = S.BrainBySpecies[static_cast<size_t>(k)] ? 1 : 0;
	}
	S.BrainLine = FString::Printf(TEXT("배운 두뇌 %d 종 [%s] · 규칙 두뇌 %d 종 [%s]"), Have.Num(), *FString::Join(Have, TEXT(" ")), Rule.Num(),
								  *FString::Join(Rule, TEXT(" ")));
	UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] %s"), *S.BrainLine);
	// 몸 클래스
	SpeciesClasses.Reset();
	SpeciesClasses.SetNum(NS);
	TArray<FString> NoBody;
	for (int32 k = 0; k < NS; ++k)
	{
		const EcoR10DemoImpl::FVis* V = EcoR10DemoImpl::FindVis(S.Species[static_cast<size_t>(k)].Id);
		UClass* Cls = nullptr;
		if (V)
		{
			for (const TCHAR* P : V->Paths)
			{
				if (P && !Cls)
				{
					Cls = LoadClass<AEcoCreatureRepresentationActor>(nullptr, P, nullptr, LOAD_NoWarn | LOAD_Quiet);
				}
			}
		}
		SpeciesClasses[k] = Cls;
		if (!Cls)
		{
			NoBody.Add(UTF8_TO_TCHAR(S.Species[static_cast<size_t>(k)].Id.c_str()));
		}
	}
	SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	BasicMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	S.BodyLine = NoBody.IsEmpty() ? FString::Printf(TEXT("몸: %d 종 모두 표현 BP"), NS)
								  : FString::Printf(TEXT("몸: 표현 BP %d 종 · 색 공 자리표시 %d 종 [%s]"), NS - NoBody.Num(), NoBody.Num(), *FString::Join(NoBody, TEXT(" ")));
	UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] %s"), *S.BodyLine);
	return true;
}

// -----------------------------------------------------------------------------
// 땅 훑기 → 코어 층 → 세계
// -----------------------------------------------------------------------------

void UEcoR10DemoSubsystem::ChooseCenter()
{
	FEcoR10DemoState& S = *State;
	UWorld* World = GetWorld();
	if (S.bHasAt)
	{
		S.Center = FVector(S.AtM.X * 100.0, S.AtM.Y * 100.0, 0.0);
		S.CenterLabel = TEXT("명령줄 -EcoR10DemoAt");
		return;
	}
	APlayerController* PC = World->GetFirstPlayerController();
	if (const APawn* Pawn = PC ? PC->GetPawn() : nullptr)
	{
		S.Center = Pawn->GetActorLocation();
		S.CenterLabel = FString::Printf(TEXT("플레이어 몸 %s"), *Pawn->GetName());
		return;
	}
	const APlayerStart* Start = nullptr;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		if (!Start || It->GetName().Compare(Start->GetName(), ESearchCase::CaseSensitive) < 0)
		{
			Start = *It;
		}
	}
	if (Start)
	{
		S.Center = Start->GetActorLocation();
		S.CenterLabel = FString::Printf(TEXT("PlayerStart %s"), *Start->GetName());
		return;
	}
	S.Center = FVector::ZeroVector;
	S.CenterLabel = TEXT("월드 원점");
}

double UEcoR10DemoSubsystem::GroundCm(double X, double Y, double FallbackCm) const
{
	for (const ALandscapeProxy* L : State->Lands)
	{
		if (IsValid(L))
		{
			if (const TOptional<float> H = L->GetHeightAtLocation(FVector(X, Y, 0.0)); H.IsSet())
			{
				return H.GetValue();
			}
		}
	}
	return FallbackCm;
}

bool UEcoR10DemoSubsystem::ScanAndBuild(FString& OutError, bool bLastTry)
{
	using namespace EcoR10DemoImpl;
	FEcoR10DemoState& S = *State;
	UWorld* World = GetWorld();
	const double T0 = FPlatformTime::Seconds();
	ChooseCenter();
	S.Lands.Reset();
	for (TActorIterator<ALandscape> It(World); It; ++It)
	{
		S.Lands.Add(*It);
	}
	if (S.Lands.IsEmpty())
	{
		for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
		{
			S.Lands.Add(*It);
		}
	}
	// 물이 영역에 들어오게 (헤엄 몸 — 물고기 3 종 — 은 물이 없으면 하나도 못 선다): 가운데에서 2 km 안 가장 가까운 호수·강(WaterBody, 바다 빼고)이
	// 영역 안쪽(가운데에서 0.3 × 한 변)에 없으면, 그 물가가 가운데에서 0.3 × 한 변 떨어진 자리에 오게 가운데를 옮긴다 (-EcoR10DemoAt 이면 옮기지 않음)
	if (!S.bHasAt)
	{
		const FVector2D C0(S.Center.X, S.Center.Y);
		double BestD = 200000.0;
		FVector2D BestP = C0;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			const FString Cls = It->GetClass()->GetName();
			if (!Cls.StartsWith(TEXT("WaterBody")) || Cls.Contains(TEXT("Ocean")))
			{
				continue;
			}
			const FBox B = It->GetComponentsBoundingBox(/*bNonColliding*/ true);
			if (!B.IsValid)
			{
				continue;
			}
			const FVector2D P(FMath::Clamp(C0.X, B.Min.X, B.Max.X), FMath::Clamp(C0.Y, B.Min.Y, B.Max.Y));
			const double D = FVector2D::Distance(P, C0);
			if (D < BestD)
			{
				BestD = D;
				BestP = P;
			}
		}
		const double Keep = 0.3 * S.AreaM * 100.0;
		if (BestD < 200000.0 && BestD > Keep)
		{
			const FVector2D Dir = (C0 - BestP).GetSafeNormal();
			const FVector2D NewC = BestP + Dir * Keep;
			UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] 물이 영역 밖이라 가운데를 옮김: (%.0f, %.0f) → (%.0f, %.0f) m (가장 가까운 호수·강 %.0f m)"), C0.X / 100.0,
				   C0.Y / 100.0, NewC.X / 100.0, NewC.Y / 100.0, BestD / 100.0);
			S.Center = FVector(NewC.X, NewC.Y, S.Center.Z);
			S.CenterLabel += TEXT(" → 물가 쪽");
		}
	}
	const double CellCm = S.CellM * 100.0;
	const int32 N1 = FMath::Max(16, FMath::RoundToInt32(S.AreaM / S.CellM));
	const double HalfCm = 0.5 * N1 * CellCm;
	S.X0 = S.Center.X - HalfCm;
	S.Y0 = S.Center.Y - HalfCm;
	const int32 W = N1, H = N1;
	const int32 N = W * H;
	auto CellX = [&S, CellCm](int32 x) { return S.X0 + (x + 0.5) * CellCm; };
	auto CellY = [&S, CellCm](int32 y) { return S.Y0 + (y + 0.5) * CellCm; };
	TArray<double> Gz;
	Gz.Init(std::numeric_limits<double>::quiet_NaN(), N);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EcoR10DemoGround), false);
	for (const TPair<int64, FEcoR10Body>& P : S.Bodies)
	{
		if (const AActor* A = P.Value.Rep.Get())
		{
			Params.AddIgnoredActor(A);
		}
	}
	const FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	int32 FromLand = 0, FromTrace = 0;
	for (int32 y = 0; y < H; ++y)
	{
		for (int32 x = 0; x < W; ++x)
		{
			const double X = CellX(x), Y = CellY(y);
			const double L = GroundCm(X, Y, std::numeric_limits<double>::quiet_NaN());
			if (FMath::IsFinite(L))
			{
				Gz[y * W + x] = L;
				++FromLand;
				continue;
			}
			if (S.Lands.IsEmpty())
			{
				FHitResult Hit;
				if (World->LineTraceSingleByObjectType(Hit, FVector(X, Y, 200000.0), FVector(X, Y, -200000.0), Objects, Params))
				{
					Gz[y * W + x] = Hit.ImpactPoint.Z;
					++FromTrace;
				}
			}
		}
	}
	const int32 NoGround = N - FromLand - FromTrace;
	if (NoGround > N / 5 && !bLastTry)
	{
		OutError = FString::Printf(TEXT("땅 못 찾은 칸 %d / %d — 지형이 아직 다 안 불림 (다시 훑음)"), NoGround, N);
		return false;
	}
	// 기준 높이 = 땅 높이 가운데값 (코어 높이가 학습 맵처럼 0 둘레가 되게)
	{
		TArray<double> V;
		for (double Z : Gz)
		{
			if (FMath::IsFinite(Z))
			{
				V.Add(Z);
			}
		}
		V.Sort();
		S.Z0 = V.IsEmpty() ? S.Center.Z : V[V.Num() / 2];
	}
	EcoR10Demo::FR10Scan Sc;
	Sc.W = W;
	Sc.H = H;
	Sc.CellM = S.CellM;
	Sc.Ground.assign(static_cast<size_t>(N), std::numeric_limits<float>::quiet_NaN());
	Sc.WaterSurf.assign(static_cast<size_t>(N), std::numeric_limits<float>::quiet_NaN());
	Sc.Block.assign(static_cast<size_t>(N), 0);
	Sc.Canopy.assign(static_cast<size_t>(N), 0);
	Sc.Rock.assign(static_cast<size_t>(N), 0);
	Sc.Bush.assign(static_cast<size_t>(N), 0.0f);
	for (int32 k = 0; k < N; ++k)
	{
		if (FMath::IsFinite(Gz[k]))
		{
			Sc.Ground[static_cast<size_t>(k)] = static_cast<float>((Gz[k] - S.Z0) / 100.0);
		}
	}
	// 물: 바다 = 수면 높이 (WaterBodyOcean 액터 Z), 호수·강 = 그 물 몸체 충돌 선 검사 (R9 데모 훑기와 같은 꼴)
	const FBox Area(FVector(S.X0, S.Y0, -1e7), FVector(S.X0 + W * CellCm, S.Y0 + H * CellCm, 1e7));
	auto Over2D = [&Area](const FBox& B)
	{ return B.IsValid && B.Max.X >= Area.Min.X && B.Min.X <= Area.Max.X && B.Max.Y >= Area.Min.Y && B.Min.Y <= Area.Max.Y; };
	double OceanZ = -std::numeric_limits<double>::infinity();
	TArray<AActor*> Waters;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		const FString Cls = It->GetClass()->GetName();
		if (!Cls.StartsWith(TEXT("WaterBody")))
		{
			continue;
		}
		if (Cls.Contains(TEXT("Ocean")))
		{
			OceanZ = FMath::Max(OceanZ, It->GetActorLocation().Z);
		}
		else
		{
			Waters.Add(*It);
		}
	}
	int32 WaterCells = 0;
	if (FMath::IsFinite(OceanZ))
	{
		for (int32 k = 0; k < N; ++k)
		{
			if (FMath::IsFinite(Gz[k]) && Gz[k] < OceanZ - 5.0)
			{
				Sc.WaterSurf[static_cast<size_t>(k)] = static_cast<float>((OceanZ - S.Z0) / 100.0);
				++WaterCells;
			}
		}
	}
	FCollisionQueryParams WaterParams(SCENE_QUERY_STAT(EcoR10DemoWater), true);
	for (AActor* A : Waters)
	{
		TInlineComponentArray<UPrimitiveComponent*> Prims(A);
		TArray<UPrimitiveComponent*> Hits;
		FBox Box(ForceInit);
		for (UPrimitiveComponent* C : Prims)
		{
			if (C && C->IsRegistered() && C->IsQueryCollisionEnabled())
			{
				Hits.Add(C);
				Box += C->Bounds.GetBox();
			}
		}
		if (Hits.IsEmpty() || !Over2D(Box))
		{
			continue;
		}
		const int32 Ix0 = FMath::Max(0, FMath::FloorToInt32((Box.Min.X - S.X0) / CellCm));
		const int32 Iy0 = FMath::Max(0, FMath::FloorToInt32((Box.Min.Y - S.Y0) / CellCm));
		const int32 Ix1 = FMath::Min(W - 1, FMath::FloorToInt32((Box.Max.X - S.X0) / CellCm));
		const int32 Iy1 = FMath::Min(H - 1, FMath::FloorToInt32((Box.Max.Y - S.Y0) / CellCm));
		for (int32 y = Iy0; y <= Iy1; ++y)
		{
			for (int32 x = Ix0; x <= Ix1; ++x)
			{
				const double G = Gz[y * W + x];
				if (!FMath::IsFinite(G))
				{
					continue;
				}
				const FVector Start(CellX(x), CellY(y), Box.Max.Z + 100.0);
				const FVector End(CellX(x), CellY(y), FMath::Min(Box.Min.Z, G) - 100.0);
				double Surface = -std::numeric_limits<double>::infinity();
				for (UPrimitiveComponent* C : Hits)
				{
					FHitResult Hit;
					if (C->LineTraceComponent(Hit, Start, End, WaterParams))
					{
						Surface = FMath::Max(Surface, Hit.ImpactPoint.Z);
					}
				}
				if (FMath::IsFinite(Surface) && G < Surface - 5.0)
				{
					float& Sf = Sc.WaterSurf[static_cast<size_t>(y * W + x)];
					if (!FMath::IsFinite(Sf))
					{
						++WaterCells;
					}
					Sf = FMath::IsFinite(Sf) ? FMath::Max(Sf, static_cast<float>((Surface - S.Z0) / 100.0)) : static_cast<float>((Surface - S.Z0) / 100.0);
				}
			}
		}
	}
	// 나무·바위·건물·덤불 (정적·인스턴스 메시 경계 상자)
	int32 Trees = 0, Rocks = 0, Bushes = 0, Buildings = 0;
	auto MarkBox = [&](const FBox& B, double PadCm, auto&& Fn)
	{
		const int32 Ix0 = FMath::Max(0, FMath::FloorToInt32((B.Min.X - PadCm - S.X0) / CellCm));
		const int32 Iy0 = FMath::Max(0, FMath::FloorToInt32((B.Min.Y - PadCm - S.Y0) / CellCm));
		const int32 Ix1 = FMath::Min(W - 1, FMath::FloorToInt32((B.Max.X + PadCm - S.X0) / CellCm));
		const int32 Iy1 = FMath::Min(H - 1, FMath::FloorToInt32((B.Max.Y + PadCm - S.Y0) / CellCm));
		for (int32 y = Iy0; y <= Iy1; ++y)
		{
			for (int32 x = Ix0; x <= Ix1; ++x)
			{
				Fn(y * W + x, x, y);
			}
		}
	};
	auto MarkDisc = [&](double Cx, double Cy, double RCm, auto&& Fn)
	{
		const FBox B(FVector(Cx - RCm, Cy - RCm, 0), FVector(Cx + RCm, Cy + RCm, 0));
		MarkBox(B, 0.0, [&](int32 k, int32 x, int32 y)
				{
					if (FMath::Square(CellX(x) - Cx) + FMath::Square(CellY(y) - Cy) <= RCm * RCm + 0.25 * CellCm * CellCm)
					{
						Fn(k);
					}
				});
	};
	auto Above = [&Gz](int32 k, double Z) { return !FMath::IsFinite(Gz[k]) || Z > Gz[k] + 50.0; };
	auto HandleBox = [&](const FString& MeshLower, const FBox& B, const FVector& Loc, bool bIsm)
	{
		const FVector Size = B.GetSize();
		const double Wd = FMath::Max(Size.X, Size.Y);
		if (Wd < 40.0 || Size.Z < 30.0 || !Over2D(B))
		{
			return;
		}
		if (AnyWord(MeshLower, {TEXT("pine"), TEXT("tree"), TEXT("spruce"), TEXT("birch"), TEXT("beech"), TEXT("oak"), TEXT("fir"), TEXT("palm"),
								TEXT("cactus"), TEXT("maple"), TEXT("cedar"), TEXT("willow")}))
		{
			if (Size.Z < 250.0)
			{
				// 작은 나무 = 덤불처럼 가림
				MarkDisc(Loc.X, Loc.Y, FMath::Max(60.0, 0.35 * Wd), [&](int32 k) { Sc.Bush[static_cast<size_t>(k)] = FMath::Min(1.0f, Sc.Bush[static_cast<size_t>(k)] + 0.5f); });
				++Bushes;
				return;
			}
			MarkDisc(Loc.X, Loc.Y, 45.0, [&](int32 k) { Sc.Block[static_cast<size_t>(k)] = 1; });   // 줄기 (반지름 0.45 m)
			MarkDisc(Loc.X, Loc.Y, FMath::Clamp(0.4 * Wd, 150.0, 600.0), [&](int32 k) { Sc.Canopy[static_cast<size_t>(k)] = 1; });
			Sc.Anchor.push_back((Loc.X - S.X0) / 100.0);
			Sc.Anchor.push_back((Loc.Y - S.Y0) / 100.0);
			++Trees;
			return;
		}
		if (AnyWord(MeshLower, {TEXT("bush"), TEXT("shrub"), TEXT("fern"), TEXT("hedge"), TEXT("reed")}))
		{
			MarkDisc(B.GetCenter().X, B.GetCenter().Y, FMath::Max(60.0, 0.45 * Wd), [&](int32 k) { Sc.Bush[static_cast<size_t>(k)] = FMath::Min(1.0f, Sc.Bush[static_cast<size_t>(k)] + 0.6f); });
			++Bushes;
			return;
		}
		if (AnyWord(MeshLower, {TEXT("grass"), TEXT("flower"), TEXT("clover"), TEXT("weed"), TEXT("decal"), TEXT("pebble"), TEXT("snow"), TEXT("leaf"), TEXT("moss")}))
		{
			return;
		}
		if (Wd > 20000.0)
		{
			return;   // 바닥 조각·하늘 따위
		}
		const bool bRock = AnyWord(MeshLower, {TEXT("rock"), TEXT("cliff"), TEXT("boulder"), TEXT("stone")});
		// 땅보다 50 cm 넘게 솟은 칸만 막음 (넓은 바닥 메시는 땅이라 막지 않음)
		const FBox Core = B.ExpandBy(FVector(-0.15 * Size.X, -0.15 * Size.Y, 0.0));
		MarkBox(Core, 0.0, [&](int32 k, int32, int32)
				{
					if (Above(k, B.Max.Z))
					{
						Sc.Block[static_cast<size_t>(k)] = 1;
						if (bRock)
						{
							Sc.Rock[static_cast<size_t>(k)] = 1;
						}
					}
				});
		if (bRock)
		{
			++Rocks;
			if (Wd >= 200.0)
			{
				Sc.Anchor.push_back((B.GetCenter().X - S.X0) / 100.0);
				Sc.Anchor.push_back((B.GetCenter().Y - S.Y0) / 100.0);
			}
		}
		else if (!bIsm)
		{
			++Buildings;
		}
	};
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (!A || SpawnedActors.Contains(A) || A->IsA<AEcoCreatureRepresentationActor>())
		{
			continue;
		}
		const FString Cls = A->GetClass()->GetName();
		if (Cls.Contains(TEXT("HLOD")) || Cls.StartsWith(TEXT("Landscape")) || Cls.StartsWith(TEXT("WaterBody")) || Cls.Contains(TEXT("Sky")))
		{
			continue;
		}
		TInlineComponentArray<UStaticMeshComponent*> Comps(A);
		for (UStaticMeshComponent* Comp : Comps)
		{
			const UStaticMesh* Mesh = Comp ? Comp->GetStaticMesh() : nullptr;
			if (!Mesh || !Comp->IsRegistered() || !Comp->IsVisible() || !Over2D(Comp->Bounds.GetBox()))
			{
				continue;
			}
			const FString MeshLower = Mesh->GetName().ToLower();
			if (const UInstancedStaticMeshComponent* Ism = Cast<UInstancedStaticMeshComponent>(Comp))
			{
				if (AnyWord(MeshLower, {TEXT("grass"), TEXT("flower"), TEXT("clover"), TEXT("weed"), TEXT("decal"), TEXT("pebble"), TEXT("leaf"), TEXT("moss")}))
				{
					continue;
				}
				const FBox MeshBox = Mesh->GetBoundingBox();
				const int32 Count = Ism->GetInstanceCount();
				for (int32 i = 0; i < Count; ++i)
				{
					FTransform T;
					if (Ism->GetInstanceTransform(i, T, /*bWorldSpace*/ true))
					{
						const FBox B = MeshBox.TransformBy(T);
						if (Over2D(B))
						{
							HandleBox(MeshLower, B, T.GetLocation(), true);
						}
					}
				}
			}
			else
			{
				HandleBox(MeshLower, Comp->Bounds.GetBox(), Comp->GetComponentLocation(), false);
			}
		}
	}
	EcoR10Demo::FR10MapCounts Counts;
	EcoR10::FMapLayers Layers;
	std::string Err;
	if (!EcoR10Demo::BuildLayers(Sc, S.Seed, 4.0, Layers, Counts, &Err))
	{
		OutError = FString::Printf(TEXT("지형 층 만들기 실패: %s"), UTF8_TO_TCHAR(Err.c_str()));
		return false;
	}
	// 세계
	EcoR10::FWorldConfig Cfg;
	Cfg.Map = std::move(Layers);
	Cfg.Species = S.Species;
	Cfg.Seed = S.Seed;
	Cfg.Respawn = true;
	S.IsHunter.assign(S.Species.size(), 0);
	for (int32 k = 0; k < static_cast<int32>(S.Species.size()); ++k)
	{
		const EcoR10::FSpecies& Sp = S.Species[static_cast<size_t>(k)];
		S.IsHunter[static_cast<size_t>(k)] = (Sp.Diet[EcoR10::kDietMeat] > 0.0 && Sp.KillMassRatio > 0.0) ? 1 : 0;
		EcoR10::FRosterEntry E;
		E.Species = k;
		E.Start = S.Start;
		E.Cap = (S.bEnvDemo && S.IsHunter[static_cast<size_t>(k)]) ? S.Cap * 3 : S.Cap;   // 'hunters' 때 채울 칸 (상한은 아래에서 평소로)
		Cfg.Roster.push_back(E);
	}
	if (!S.World.Init(Cfg, &Err))
	{
		OutError = FString::Printf(TEXT("R10 세계 시작 실패: %s"), UTF8_TO_TCHAR(Err.c_str()));
		return false;
	}
	// 환경 바뀜의 바탕 (평소 상한 · 처음 먹이 층 · 날씨)
	S.BaseCapOf.assign(S.Species.size(), S.Cap);
	S.World.CapOf = S.BaseCapOf;
	S.BaseCap = S.World.GCap;
	S.BaseRegen = S.World.GRegen;
	S.BaseDry = S.World.GDry;
	S.BaseCapSum = 0.0;
	for (float C : S.BaseCap)
	{
		S.BaseCapSum += C;
	}
	S.BaseCover = S.World.GCover;
	S.BaseShelter = S.World.GShelter;
	S.BaseCanopy = S.World.GCanopy;
	S.BaseCoverSum = 0.0;
	for (double C : S.BaseCover)
	{
		S.BaseCoverSum += C;
	}
	S.CoverRatio = 1.0;
	S.BaseGZ = S.World.GZ;
	S.BaseBed = S.World.GBed;
	S.BaseSurf0 = S.World.GSurf0;
	S.BaseCurX = S.World.GCurX;
	S.BaseCurY = S.World.GCurY;
	S.BaseWSys = S.World.GWSys;
	S.BaseBlock = S.World.GBlock;
	S.BaseWater = S.World.Water;
	S.BaseRainSight = S.World.Rules.RainSight;
	S.BaseWaterCells = S.BaseBlockCells = 0;
	for (size_t c = 0; c < S.BaseWSys.size(); ++c)
	{
		S.BaseWaterCells += S.BaseWSys[c] ? 1 : 0;
		S.BaseBlockCells += S.BaseBlock[c] ? 1 : 0;
	}
	S.WaterRatio = 1.0;
	S.ExtraBlock = 0;
	S.BaseRain = S.World.Rain;
	S.BaseSnow = S.World.Snow;
	S.BaseTemp = S.World.Temp;
	S.EnvNow = S.Sensed = S.BrainSet = TEXT("normal");
	S.SensedFor = 0;
	S.EnvChangedAtS = S.SwapAtS = -1.0;
	S.EnvAtNext = 0;
	S.FoodRatio = S.HunterRatio = 1.0;
	const int32 NSlot = S.World.NumSlots();
	S.Obs.assign(static_cast<size_t>(NSlot) * EcoR10::kObsDim, 0.0f);
	S.Actions.assign(static_cast<size_t>(NSlot), EcoR10::ActWatch);
	S.PX = S.World.X;
	S.PY = S.World.Y;
	S.PZ = S.World.Z;
	S.PHx = S.World.Hx;
	S.PHy = S.World.Hy;
	S.PUid = S.World.Uid;
	S.PAlive = S.World.Alive;
	const int32 NS = static_cast<int32>(S.Species.size());
	S.Births.Init(0, NS);
	S.Bites.Init(0, NS);
	for (TArray<int32>& D : S.DeathBy)
	{
		D.Init(0, NS);
	}
	double FoodSum = 0.0;
	for (double F : Counts.FoodCapSum)
	{
		FoodSum += F;
	}
	S.MapLine = FString::Printf(TEXT("영역 %d m (%d×%d 칸, %.1f m) 가운데 %s (%.0f, %.0f m) · 땅 %d(지형 %d·선 %d)·없음 %d · 물 %d 칸 · 나무 %d · 바위 %d · 덤불 %d · 건물 %d · ")
									TEXT("막힘 %d · 갓 %d · 은신처 %d (%d 칸) · 먹이 용량 합 %.0f (풍부 %.2f) · 훑기 %.2f 초"),
								S.AreaM, W, H, S.CellM, *S.CenterLabel, S.Center.X / 100.0, S.Center.Y / 100.0, FromLand + FromTrace, FromLand, FromTrace, NoGround,
								WaterCells, Trees, Rocks, Bushes, Buildings, Counts.Blocked, Counts.Canopy, Counts.Shelters, Counts.ShelterCells, FoodSum,
								Counts.Abundance, FPlatformTime::Seconds() - T0);
	UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] %s"), *S.MapLine);
	TArray<FString> Per;
	for (int32 k = 0; k < NS; ++k)
	{
		int32 Alive = 0;
		for (int32 i = 0; i < NSlot; ++i)
		{
			Alive += (S.World.Alive[static_cast<size_t>(i)] && S.World.Sp[static_cast<size_t>(i)] == k) ? 1 : 0;
		}
		Per.Add(FString::Printf(TEXT("%s %d"), UTF8_TO_TCHAR(S.Species[static_cast<size_t>(k)].Id.c_str()), Alive));
	}
	UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] 처음 개체 (슬롯 %d): %s"), NSlot, *FString::Join(Per, TEXT(" · ")));
	return true;
}

// -----------------------------------------------------------------------------
// 한 결정
// -----------------------------------------------------------------------------

void UEcoR10DemoSubsystem::StepSim()
{
	FEcoR10DemoState& S = *State;
	EcoR10::FWorld& Wd = S.World;
	S.PX = Wd.X;
	S.PY = Wd.Y;
	S.PZ = Wd.Z;
	S.PHx = Wd.Hx;
	S.PHy = Wd.Hy;
	S.PUid = Wd.Uid;
	S.PAlive = Wd.Alive;
	S.PE = Wd.E;
	Wd.Observe(S.Obs);
	EcoR10::DecideActions(Wd, S.BrainBySpecies, S.Obs, S.Seed, Wd.Decisions, S.Actions);   // 결정 번호 = 코어 Decisions (개체마다 시드 U)
	Wd.Step(S.Actions.data());
	++S.Decisions;
	while (S.EnvAtNext < S.EnvAt.Num() && S.Decisions * EcoR10DemoImpl::kDecisionS >= S.EnvAt[S.EnvAtNext].Key)
	{
		ApplyEnv(S.EnvAt[S.EnvAtNext].Value, TEXT("-EcoR10EnvAt"));
		++S.EnvAtNext;
	}
	SenseEnv();
	const double Now = GetWorld()->GetTimeSeconds();
	const int32 NS = static_cast<int32>(S.Species.size());
	for (const EcoR10::FEvent& E : Wd.Events)
	{
		const int32 A = E.A;
		if (A < 0 || A >= Wd.NumSlots())
		{
			continue;
		}
		const int32 Sp = Wd.Sp[static_cast<size_t>(A)];
		if (Sp < 0 || Sp >= NS)
		{
			continue;
		}
		if (E.Kind == EcoR10::EvDeath)
		{
			// 원인 (EcoR10::ECause): 1 물림 → 칸 1 · 3 굶음 → 칸 2 · 4 물 밖·숨 → 칸 3 · 반격(2)·상처(5) → 칸 0 (그 밖)
			const int32 C = E.Cause == EcoR10::CauseBitten ? 1 : E.Cause == EcoR10::CauseStarved ? 2 : E.Cause == EcoR10::CauseOutOfWater ? 3 : 0;
			++S.DeathBy[C][Sp];
			const int64 Uid = E.UidA > 0 ? E.UidA : S.PUid[static_cast<size_t>(A)];
			if (FEcoR10Body* B = S.Bodies.Find(Uid))
			{
				if (!B->bDead)
				{
					B->bDead = true;
					B->DeadAt = Now;
					B->RemoveAt = Now + 20.0;
					B->Corpse = BodyLocation(A, 1.0);
					if (const AActor* Body = B->Rep.IsValid() ? static_cast<const AActor*>(B->Rep.Get()) : B->Ball.Get())
					{
						B->Corpse = Body->GetActorLocation();
						B->CorpseYaw = Body->GetActorRotation().Yaw;
					}
				}
			}
		}
		else if (E.Kind == EcoR10::EvBirth)
		{
			S.Births[Sp] += FMath::Max(1, E.B);   // 태어남: A 어미 칸 · B 새끼 수
		}
		else if (E.Kind == EcoR10::EvBite)
		{
			++S.Bites[Sp];
			if (FEcoR10Body* B = S.Bodies.Find(E.UidA > 0 ? E.UidA : Wd.Uid[static_cast<size_t>(A)]))
			{
				B->AttackUntil = Now + 0.6;
			}
		}
	}
	// 녹화 기록: 따라가는 개체가 이 걸음에 한 일 (다음 녹화 프레임에 frames.csv 로 나감)
	if (!S.CaptureCsv.IsEmpty() && S.CamUid > 0)
	{
		for (int32 i = 0; i < Wd.NumSlots(); ++i)
		{
			if (Wd.Alive[static_cast<size_t>(i)] && Wd.Uid[static_cast<size_t>(i)] == S.CamUid)
			{
				S.SubjAct = Wd.Action[static_cast<size_t>(i)];
				S.SubjEat += S.SubjAct == EcoR10::ActEat ? 1 : 0;
				break;
			}
		}
		const auto UidOf = [&S, &Wd](int32 Slot, int64 Given, bool bBefore) -> int64
		{
			if (Given > 0)
			{
				return Given;
			}
			if (Slot < 0 || Slot >= Wd.NumSlots())
			{
				return 0;
			}
			return bBefore && S.PUid.size() > static_cast<size_t>(Slot) ? S.PUid[static_cast<size_t>(Slot)] : Wd.Uid[static_cast<size_t>(Slot)];
		};
		for (const EcoR10::FEvent& E : Wd.Events)
		{
			const auto SpOf = [&Wd](int32 Slot) { return Slot >= 0 && Slot < Wd.NumSlots() ? Wd.Sp[static_cast<size_t>(Slot)] : -1; };
			if (E.Kind == EcoR10::EvBite)
			{
				if (UidOf(E.A, E.UidA, false) == S.CamUid)
				{
					++S.SubjBit;
					S.SubjOther = SpOf(E.B);   // 물린 쪽
				}
				if (UidOf(E.B, E.UidB, false) == S.CamUid)
				{
					++S.SubjGotBit;
					S.SubjOther = SpOf(E.A);   // 문 쪽
				}
			}
			else if (E.Kind == EcoR10::EvDeath && UidOf(E.A, E.UidA, true) == S.CamUid)
			{
				S.SubjDied = FMath::Max(1, E.Cause);
				S.SubjOther = SpOf(E.B);   // 죽인 쪽 (없으면 -1)
			}
		}
	}
}

FVector UEcoR10DemoSubsystem::BodyLocation(int32 i, double Alpha) const
{
	const FEcoR10DemoState& S = *State;
	const EcoR10::FWorld& Wd = S.World;
	const size_t k = static_cast<size_t>(i);
	const bool bPrev = S.PUid.size() > k && S.PUid[k] == Wd.Uid[k] && S.PAlive[k];
	const double Cx = bPrev ? FMath::Lerp(S.PX[k], Wd.X[k], Alpha) : Wd.X[k];
	const double Cy = bPrev ? FMath::Lerp(S.PY[k], Wd.Y[k], Alpha) : Wd.Y[k];
	const double Cz = bPrev ? FMath::Lerp(S.PZ[k], Wd.Z[k], Alpha) : Wd.Z[k];
	const double X = S.X0 + Cx * 100.0, Y = S.Y0 + Cy * 100.0;
	const double CoreGround = S.Z0 + (Wd.DisplayZ(i) - (Wd.Airborne[k] ? Wd.Z[k] : 0.0)) * 100.0;
	if (Wd.Swimming[k])
	{
		return FVector(X, Y, S.Z0 + Cz * 100.0);
	}
	const double G = GroundCm(X, Y, CoreGround);
	if (Wd.Airborne[k])
	{
		return FVector(X, Y, G + Cz * 100.0);
	}
	return FVector(X, Y, G);
}

// -----------------------------------------------------------------------------
// 틱
// -----------------------------------------------------------------------------

void UEcoR10DemoSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!State)
	{
		return;
	}
	FEcoR10DemoState& S = *State;
	UWorld* World = GetWorld();
	if (!World || S.Phase == FEcoR10DemoState::EPhase::Off || S.Phase == FEcoR10DemoState::EPhase::Failed)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	if (S.QuitCountdown > 0 && --S.QuitCountdown == 0)
	{
		FPlatformMisc::RequestExit(false, TEXT("EcoR10Demo"));
		return;
	}
	if (S.Phase == FEcoR10DemoState::EPhase::Waiting)
	{
		if (Now < S.NextScanAt)
		{
			return;
		}
		++S.ScanTries;
		const bool bLast = S.ScanTries >= 10;
		FString Err;
		if (!ScanAndBuild(Err, bLast))
		{
			if (bLast)
			{
				Fail(Err);
			}
			else
			{
				UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] 훑기 %d 번째: %s"), S.ScanTries, *Err);
				S.NextScanAt = Now + 3.0;
			}
			return;
		}
		S.Phase = FEcoR10DemoState::EPhase::Running;
		S.RunningSince = Now;
		S.NextLogAt = 30.0;
		S.Acc = 0.0;
		S.NextCycleAt = Now + FMath::Max(1.0f, S.CamCycle);
		PickSubject(-1, 1);
		for (int32 t = 0; !S.CamSpeciesId.IsEmpty() && t < static_cast<int32>(S.Species.size()); ++t)
		{
			if (S.CamSpecies >= 0 && S.CamSpeciesId.Equals(UTF8_TO_TCHAR(S.Species[static_cast<size_t>(S.CamSpecies)].Id.c_str())))
			{
				break;
			}
			PickSubject(S.CamSpecies, 1);
		}
		return;
	}
	// 시험용 환경 바꾸기 (콘솔 eco.R10Demo.Env — 값이 바뀔 때 한 번)
	{
		const FString Cv = EcoR10DemoImpl::CVarEnv.GetValueOnGameThread().TrimStartAndEnd().ToLower();
		if (Cv != S.EnvCVarSeen)
		{
			S.EnvCVarSeen = Cv;
			if (!Cv.IsEmpty())
			{
				ApplyEnv(Cv, TEXT("콘솔 eco.R10Demo.Env"));
			}
		}
	}
	// 돌기
	const float Speed = FMath::Clamp(EcoR10DemoImpl::CVarSpeed.GetValueOnGameThread(), 0.0f, 20.0f);
	S.Acc += FMath::Min(DeltaTime, 0.25f) * Speed;
	int32 Steps = 0;
	while (S.Acc >= EcoR10DemoImpl::kDecisionS && Steps < 6)
	{
		StepSim();
		S.Acc -= EcoR10DemoImpl::kDecisionS;
		++Steps;
	}
	if (S.Acc >= EcoR10DemoImpl::kDecisionS)
	{
		S.Acc = 0.0;   // 너무 밀렸으면 버림 (화면이 따라가게)
	}
	const double Alpha = FMath::Clamp(S.Acc / EcoR10DemoImpl::kDecisionS, 0.0, 1.0);
	SyncBodies(Alpha, DeltaTime);
	if (Now >= S.NextHideAt && EcoR10DemoImpl::CVarHide.GetValueOnGameThread() != 0)
	{
		HideOthers();
		S.NextHideAt = Now + 2.0;
	}
	HandleKeys();
	if (S.CamCycle > 0.0f && Now >= S.NextCycleAt)
	{
		S.NextCycleAt = Now + S.CamCycle;
		PickSubject(S.CamSpecies, 1);
	}
	UpdateCamera(DeltaTime);
	TickCapture(DeltaTime);
	if (S.ExitAtSim > 0.0 && S.Decisions * EcoR10DemoImpl::kDecisionS >= S.ExitAtSim && S.QuitCountdown < 0)
	{
		LogSummary(TEXT("끝냄 (-EcoR10ExitAfter)"));   // 같은 꼬리표 (정리 도구가 이 줄을 찾음)
		S.QuitCountdown = 3;
	}
	if (S.ExitAfter > 0.0f && Now - S.RunningSince >= S.ExitAfter && S.QuitCountdown < 0)
	{
		LogSummary(TEXT("끝냄 (-EcoR10ExitAfter)"));
		S.QuitCountdown = 3;
	}
	if (Now - S.RunningSince >= S.NextLogAt)
	{
		S.NextLogAt += 30.0;
		LogSummary(TEXT("30 초마다"));
	}
}

// -----------------------------------------------------------------------------
// 환경 바뀜 · 감지기 · 두뇌 바꿔 끼우기 (11-30 적응 시연)
//   세계(코어) 규칙은 그대로 두고 먹이 층 · 날씨 · 사냥꾼 상한만 바꾼다(파이썬 r10/envs.py 와 같은 값). 감지기는 바꾼 값을 직접 보지 않고
//   세계를 읽는다: 먹이 용량 합(처음 대비) · 산 사냥꾼 수(평소 상한 대비) · 눈. 같은 판정이 20 결정(약 5 초) 이어지면
//   S.Dir/env/<환경>/<종>.r10brain 이 있는 종만 그 두뇌로 바꾸고, 없는 종은 평소 두뇌 그대로. Play 는 멈추지 않는다.
// -----------------------------------------------------------------------------

void UEcoR10DemoSubsystem::ApplyEnv(const FString& InName, const TCHAR* Why)
{
	FEcoR10DemoState& S = *State;
	const FString Name = InName.TrimStartAndEnd().ToLower();
	if (!EcoR10DemoImpl::IsEnvName(Name))
	{
		UE_LOG(LogEcoR10Demo, Warning, TEXT("[EcoR10Demo] 모르는 환경 '%s' (normal · drought · winter · hunters · deforest · plenty · peace · catastrophe · flood · dryup · quake · storm)"), *Name);
		return;
	}
	if (Name == S.EnvNow)
	{
		return;
	}
	if ((Name == TEXT("hunters") || Name == TEXT("catastrophe")) && !S.bEnvDemo)
	{
		UE_LOG(LogEcoR10Demo, Warning, TEXT("[EcoR10Demo] 사냥꾼 늘리기는 -EcoR10EnvDemo 로 시작해야 함 (사냥꾼 칸을 미리 잡아 둠) — 그대로 둠"));
		return;
	}
	EcoR10::FWorld& Wd = S.World;
	LogSummary(*FString::Printf(TEXT("환경 바뀜 직전 (%s → %s)"), *S.EnvNow, *Name));
	const float K = (Name == TEXT("drought") || Name == TEXT("catastrophe")) ? 0.2f : Name == TEXT("winter") ? 0.35f : Name == TEXT("plenty") ? 3.0f : 1.0f;
	for (size_t i = 0; i < Wd.GCap.size() && i < S.BaseCap.size(); ++i)
	{
		Wd.GCap[i] = S.BaseCap[i] * K;
		Wd.GRegen[i] = S.BaseRegen[i] * K;
		Wd.GDry[i] = S.BaseDry[i] * K;
		Wd.GFood[i] = FMath::Min(Wd.GFood[i], static_cast<double>(Wd.GCap[i]));
	}
	// 숲이 사라짐: 덤불 · 나무 그늘(가림) · 은신처 · 나무 지붕(새 뜨고 앉기) 층을 0 으로, 다른 환경이면 처음대로 (envs.py NO_COVER)
	const bool bNoCover = Name == TEXT("deforest") || Name == TEXT("catastrophe");
	if (Wd.GCover.size() == S.BaseCover.size() && Wd.GShelter.size() == S.BaseShelter.size() && Wd.GCanopy.size() == S.BaseCanopy.size())
	{
		for (size_t i = 0; i < Wd.GCover.size(); ++i)
		{
			Wd.GCover[i] = bNoCover ? 0.0 : S.BaseCover[i];
		}
		for (size_t i = 0; i < Wd.GShelter.size(); ++i)
		{
			Wd.GShelter[i] = bNoCover ? 0 : S.BaseShelter[i];
		}
		for (size_t i = 0; i < Wd.GCanopy.size(); ++i)
		{
			Wd.GCanopy[i] = bNoCover ? 0 : S.BaseCanopy[i];
		}
	}
	// 지형 · 물 · 시야 배수는 처음대로 돌린 뒤 그 환경만 바꿈 (envs.py TERRAIN_ENVS)
	if (Wd.GZ.size() == S.BaseGZ.size() && Wd.GWSys.size() == S.BaseWSys.size())
	{
		Wd.GZ = S.BaseGZ;
		Wd.GBed = S.BaseBed;
		Wd.GSurf0 = S.BaseSurf0;
		Wd.GCurX = S.BaseCurX;
		Wd.GCurY = S.BaseCurY;
		Wd.GWSys = S.BaseWSys;
		Wd.GBlock = S.BaseBlock;
		Wd.Water = S.BaseWater;
		Wd.Rules.RainSight = S.BaseRainSight;
	}
	FString Terrain;
	if (Name == TEXT("flood"))
	{
		Terrain = FString::Printf(TEXT(" · 잠긴 칸 %d"), EcoR10DemoImpl::Flood(Wd));
	}
	else if (Name == TEXT("dryup"))
	{
		Terrain = FString::Printf(TEXT(" · 마른 물 칸 %d / %d"), EcoR10DemoImpl::Dryup(Wd), S.BaseWaterCells);
	}
	else if (Name == TEXT("quake"))
	{
		Terrain = FString::Printf(TEXT(" · 바위 벽 칸 %d"), EcoR10DemoImpl::Quake(Wd, static_cast<int32>(S.Seed)));
	}
	else if (Name == TEXT("storm"))
	{
		EcoR10DemoImpl::Storm(Wd);
		Terrain = TEXT(" · 시야 × 0.35 · 물 불어남 · 물살 × 3");
	}
	Wd.LayersChanged();
	// 날씨 (envs.py WEATHER: 비 · 눈 · 기온)
	if (Name == TEXT("winter") || Name == TEXT("catastrophe"))
	{
		Wd.SetWeather(0.0, 1.0, 0.05);
	}
	else if (Name == TEXT("flood"))
	{
		Wd.SetWeather(1.0, 0.0, 0.5);
	}
	else if (Name == TEXT("dryup"))
	{
		Wd.SetWeather(0.0, 0.0, 1.0);
	}
	else if (Name == TEXT("storm"))
	{
		Wd.SetWeather(1.0, 0.0, 0.3);
	}
	else
	{
		Wd.SetWeather(S.BaseRain, S.BaseSnow, S.BaseTemp);
	}
	const int32 Mult =(Name == TEXT("hunters") || Name == TEXT("catastrophe")) ? 3 : Name == TEXT("peace") ? 0 : 1;
	int32 Added = 0, Removed = 0;
	for (size_t k = 0; k < S.Species.size() && k < S.BaseCapOf.size(); ++k)
	{
		if (!S.IsHunter[k])
		{
			continue;
		}
		const int32 Cap = S.BaseCapOf[k] * Mult;
		Wd.CapOf[k] = Cap;
		if (Mult == 0)
		{
			// 사냥꾼 사라짐: 산 사냥꾼을 죽음(사건 · 사체) 없이 세계에서 걷음. 상한 0 이라 되살아나지 않고, 평소로 돌아오면 되살리기가 다시 채움
			for (int32 i = 0; i < Wd.NumSlots(); ++i)
			{
				const size_t ii = static_cast<size_t>(i);
				if (Wd.Sp[ii] == static_cast<int>(k) && Wd.Alive[ii])
				{
					Wd.Alive[ii] = 0;
					Wd.Pregnant[ii] = 0;
					Wd.Father.erase(i);
					Wd.DeadWait[ii] = 0;
					++Removed;
				}
			}
			continue;
		}
		if (Mult <= 1)
		{
			continue;
		}
		int32 NAlive = 0;
		for (int32 i = 0; i < Wd.NumSlots(); ++i)
		{
			NAlive += (Wd.Alive[static_cast<size_t>(i)] && Wd.Sp[static_cast<size_t>(i)] == static_cast<int>(k)) ? 1 : 0;
		}
		for (int32 i = 0; i < Wd.NumSlots() && NAlive < Cap; ++i)
		{
			const size_t ii = static_cast<size_t>(i);
			if (Wd.Sp[ii] == static_cast<int>(k) && !Wd.Alive[ii] && Wd.DeadWait[ii] == 0 && Wd.Spawn(i, 0.7, false, 0.0, 0.0))
			{
				++NAlive;
				++Added;
			}
		}
	}
	S.EnvNow = Name;
	S.EnvChangedAtS = S.Decisions * EcoR10DemoImpl::kDecisionS;
	UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] 환경 바뀜 (%s): %s — 먹이 × %.2f · 눈 %s · 비 %.1f · 숨을 곳 %s · 사냥꾼 상한 × %d (새로 %d 마리 · 걷음 %d 마리)%s · 시뮬 %.0f 초"), Why,
		   EcoR10DemoImpl::EnvKo(Name), K, Wd.Snow > 0.5 ? TEXT("옴") : TEXT("없음"), Wd.Rain, bNoCover ? TEXT("없앰") : TEXT("그대로"), Mult, Added, Removed, *Terrain,
		   S.EnvChangedAtS);
}

void UEcoR10DemoSubsystem::SenseEnv()
{
	FEcoR10DemoState& S = *State;
	if (S.Decisions % 4 != 0)
	{
		return;
	}
	const EcoR10::FWorld& Wd = S.World;
	double CapSum = 0.0;
	for (float C : Wd.GCap)
	{
		CapSum += C;
	}
	S.FoodRatio = S.BaseCapSum > 0.0 ? CapSum / S.BaseCapSum : 1.0;
	int32 Hunters = 0, HunterBase = 0;
	for (int32 i = 0; i < Wd.NumSlots(); ++i)
	{
		const int Sp = Wd.Sp[static_cast<size_t>(i)];
		Hunters += (Wd.Alive[static_cast<size_t>(i)] && Sp >= 0 && Sp < static_cast<int>(S.IsHunter.size()) && S.IsHunter[static_cast<size_t>(Sp)]) ? 1 : 0;
	}
	for (size_t k = 0; k < S.IsHunter.size() && k < S.BaseCapOf.size(); ++k)
	{
		HunterBase += S.IsHunter[k] ? S.BaseCapOf[k] : 0;
	}
	S.HunterRatio = HunterBase > 0 ? static_cast<double>(Hunters) / HunterBase : 1.0;
	double CoverSum = 0.0;
	for (double C : Wd.GCover)
	{
		CoverSum += C;
	}
	S.CoverRatio = S.BaseCoverSum > 0.0 ? CoverSum / S.BaseCoverSum : 1.0;
	int32 WaterCells = 0, BlockCells = 0;
	for (size_t c = 0; c < Wd.GWSys.size(); ++c)
	{
		WaterCells += Wd.GWSys[c] ? 1 : 0;
		BlockCells += Wd.GBlock[c] ? 1 : 0;
	}
	S.WaterRatio = S.BaseWaterCells > 0 ? static_cast<double>(WaterCells) / S.BaseWaterCells : (WaterCells > 0 ? 99.0 : 1.0);
	S.ExtraBlock = BlockCells - S.BaseBlockCells;
	const int32 NCell = FMath::Max(static_cast<int32>(Wd.GWSys.size()), 1);
	// 판정 차례: 숨을 곳 + 먹이 둘 다 사라짐(대재앙 — 다른 환경 하나로는 안 생김) → 숨을 곳 → 물 넓이(홍수 · 마름) → 막힘(지진) → 큰비와 안개(폭풍우)
	// → 먹이(적음 · 많음) → 사냥꾼(많음 · 없음). 물 칸 · 막힘 칸은 평소에 안 바뀌고(수위 출렁임은 물 칸 수를 바꾸지 않음), 홍수는 땅 먹이가 줄어도 먹이보다 먼저 본다.
	// 평소에도 사냥꾼은 죽고 되살아나 비가 출렁이므로 문턱은 넉넉히. 대재앙은 사냥꾼이 굶어 줄어도 흔들리지 않게 숨을 곳 · 먹이만 본다
	const FString Label = (S.CoverRatio < 0.2 && S.FoodRatio < 0.5) ? FString(TEXT("catastrophe"))
		: S.CoverRatio < 0.2 ? FString(TEXT("deforest"))
		: (WaterCells - S.BaseWaterCells > NCell / 20) ? FString(TEXT("flood"))
		: (S.BaseWaterCells > 0 && S.WaterRatio < 0.6) ? FString(TEXT("dryup"))
		: (S.ExtraBlock > NCell / 100) ? FString(TEXT("quake"))
		: (Wd.Rain > 0.5 && Wd.Rules.RainSight < 0.5) ? FString(TEXT("storm"))
		: S.FoodRatio < 0.5 ?FString(Wd.Snow > 0.5 ? TEXT("winter") : TEXT("drought"))
		: S.FoodRatio > 2.0 ? FString(TEXT("plenty"))
		: S.HunterRatio > 1.6 ? FString(TEXT("hunters"))
		: S.HunterRatio < 0.1 ? FString(TEXT("peace")) : FString(TEXT("normal"));
	if (Label == S.Sensed)
	{
		S.SensedFor += 4;
	}
	else
	{
		S.Sensed = Label;
		S.SensedFor = 4;
	}
	if (S.bAdapt && S.Sensed != S.BrainSet && S.SensedFor >= 20)
	{
		SwapBrains(S.Sensed);
		return;
	}
	// 폴더 감시: 이어 학습이 같은 환경 두뇌를 새로 내보내면(파일 시각이 더 새로우면) Play 를 멈추지 않고 다시 끼움
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (S.bAdapt && S.BrainSet != TEXT("normal") && Now >= S.NextWatchAt)
	{
		S.NextWatchAt = Now + 5.0;
		const FString EnvDir = FPaths::Combine(S.Dir, TEXT("env"), S.BrainSet);
		FDateTime Newest = FDateTime::MinValue();
		for (const EcoR10::FSpecies& Sp : S.Species)
		{
			const FDateTime T = IFileManager::Get().GetTimeStamp(*FPaths::Combine(EnvDir, FString(UTF8_TO_TCHAR(Sp.Id.c_str())) + TEXT(".r10brain")));
			if (T != FDateTime::MinValue() && T > Newest)
			{
				Newest = T;
			}
		}
		if (Newest > S.BrainStamp + FTimespan::FromSeconds(2.0))
		{
			SwapBrains(S.BrainSet);
		}
	}
}

void UEcoR10DemoSubsystem::SwapBrains(const FString& Set)
{
	FEcoR10DemoState& S = *State;
	const int32 NS = static_cast<int32>(S.Species.size());
	std::vector<EcoR10::FBrain> Next = S.BaseBrains;
	std::vector<uint8_t> Has = S.BaseHas;
	TArray<FString> Changed;
	const FString EnvDir = FPaths::Combine(S.Dir, TEXT("env"), Set);
	if (Set != TEXT("normal"))
	{
		for (int32 k = 0; k < NS; ++k)
		{
			const FString Id = UTF8_TO_TCHAR(S.Species[static_cast<size_t>(k)].Id.c_str());
			TArray<uint8> Bytes;
			if (!FFileHelper::LoadFileToArray(Bytes, *FPaths::Combine(EnvDir, Id + TEXT(".r10brain")), FILEREAD_Silent))
			{
				continue;
			}
			EcoR10::FBrain B;
			std::string BErr;
			if (!EcoR10::LoadBrain(Bytes.GetData(), static_cast<size_t>(Bytes.Num()), B, &BErr))
			{
				UE_LOG(LogEcoR10Demo, Warning, TEXT("[EcoR10Demo] %s/%s 두뇌 거부 (%s) — 평소 두뇌 그대로"), *Set, *Id, UTF8_TO_TCHAR(BErr.c_str()));
				continue;
			}
			Next[static_cast<size_t>(k)] = std::move(B);
			Has[static_cast<size_t>(k)] = 1;
			Changed.Add(Id);
		}
	}
	FDateTime Newest = FDateTime::MinValue();
	if (Set != TEXT("normal"))
	{
		for (const FString& Id : Changed)
		{
			const FDateTime T = IFileManager::Get().GetTimeStamp(*FPaths::Combine(EnvDir, Id + TEXT(".r10brain")));
			Newest = T > Newest ? T : Newest;
		}
	}
	const bool bRefresh = Set == S.BrainSet;
	S.BrainStamp = Newest;
	++S.SwapCount;
	LogSummary(*FString::Printf(TEXT("두뇌 교체 직전 (%s → %s%s)"), *S.BrainSet, *Set, bRefresh ? TEXT(" · 새 파일") : TEXT("")));
	S.Brains = std::move(Next);
	for (int32 k = 0; k < NS; ++k)
	{
		S.BrainBySpecies[static_cast<size_t>(k)] = Has[static_cast<size_t>(k)] ? &S.Brains[static_cast<size_t>(k)] : nullptr;
	}
	S.BrainSet = Set;
	S.SwapAtS = S.Decisions * EcoR10DemoImpl::kDecisionS;
	S.SwapSpecies = Changed;
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	S.Notice = bRefresh ? FString::Printf(TEXT("이어 학습한 새 두뇌 도착 → 다시 교체 %d 종"), Changed.Num())
		: Set == TEXT("normal") ? FString(TEXT("환경이 평소로 — 평소 두뇌로 되돌림"))
		: Changed.Num() > 0 ? FString::Printf(TEXT("환경 바뀜 알아챔: %s → 두뇌 교체 %d 종"), EcoR10DemoImpl::EnvKo(Set), Changed.Num())
		: FString::Printf(TEXT("환경 바뀜 알아챔: %s — 이 환경 두뇌 없음, 그대로"), EcoR10DemoImpl::EnvKo(Set));
	S.NoticeUntil = Now + 8.0;
	UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] 두뇌 교체: %s (먹이 %.0f %% · 사냥꾼 %.2f 배 · 시뮬 %.0f 초) — %d 종 [%s] · 폴더 %s"), *S.Notice, 100.0 * S.FoodRatio,
		   S.HunterRatio, S.SwapAtS, Changed.Num(), *FString::Join(Changed, TEXT(" ")), Set == TEXT("normal") ? *S.Dir : *EnvDir);
}


void UEcoR10DemoSubsystem::LogSummary(const TCHAR* Tag)
{
	FEcoR10DemoState& S = *State;
	const EcoR10::FWorld& Wd = S.World;
	const int32 NS = static_cast<int32>(S.Species.size());
	TArray<FString> Parts;
	int32 Total = 0;
	for (int32 k = 0; k < NS; ++k)
	{
		int32 Alive = 0;
		for (int32 i = 0; i < Wd.NumSlots(); ++i)
		{
			Alive += (Wd.Alive[static_cast<size_t>(i)] && Wd.Sp[static_cast<size_t>(i)] == k) ? 1 : 0;
		}
		Total += Alive;
		Parts.Add(FString::Printf(TEXT("%s %d(물림 %d·굶음 %d·물 %d·기타 %d·물기 %d·남 %d)"), UTF8_TO_TCHAR(S.Species[static_cast<size_t>(k)].Id.c_str()), Alive,
								  S.DeathBy[1][k], S.DeathBy[2][k], S.DeathBy[3][k], S.DeathBy[0][k], S.Bites[k], S.Births[k]));
	}
	int32 Reps = 0, Balls = 0;
	for (const TPair<int64, FEcoR10Body>& P : S.Bodies)
	{
		Reps += P.Value.Rep.IsValid() ? 1 : 0;
		Balls += P.Value.Ball.IsValid() ? 1 : 0;
	}
	UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] %s — 결정 %lld · 시뮬 %.0f 초 · 산 %d (종 %d) · 몸 BP %d · 공 %d · %s"), Tag, S.Decisions,
		   S.Decisions * EcoR10DemoImpl::kDecisionS, Total, NS, Reps, Balls, *FString::Join(Parts, TEXT(" · ")));
}

// -----------------------------------------------------------------------------
// 몸
// -----------------------------------------------------------------------------

void UEcoR10DemoSubsystem::SyncBodies(double Alpha, float DeltaTime)
{
	using namespace EcoR10DemoImpl;
	FEcoR10DemoState& S = *State;
	EcoR10::FWorld& Wd = S.World;
	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	const int32 NSlot = Wd.NumSlots();
	for (TPair<int64, FEcoR10Body>& P : S.Bodies)
	{
		P.Value.bSeen = false;
	}
	for (int32 i = 0; i < NSlot; ++i)
	{
		const size_t k = static_cast<size_t>(i);
		if (!Wd.Alive[k] || Wd.Uid[k] <= 0)
		{
			continue;
		}
		const int64 Uid = Wd.Uid[k];
		const int32 Sp = Wd.Sp[k];
		if (Sp < 0 || Sp >= SpeciesClasses.Num())
		{
			continue;
		}
		const FVector Pos = BodyLocation(i, Alpha);
		const bool bPrev = S.PUid[k] == Uid && S.PAlive[k];
		const double Yaw1 = FMath::RadiansToDegrees(FMath::Atan2(Wd.Hy[k], Wd.Hx[k]));
		const double Yaw0 = bPrev ? FMath::RadiansToDegrees(FMath::Atan2(S.PHy[k], S.PHx[k])) : Yaw1;
		const double Yaw = Yaw0 + FMath::FindDeltaAngleDegrees(Yaw0, Yaw1) * Alpha;
		FEcoR10Body* B = S.Bodies.Find(Uid);
		if (!B)
		{
			FEcoR10Body NB;
			NB.Species = Sp;
			FActorSpawnParameters SP;
			SP.ObjectFlags |= RF_Transient;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (UClass* Cls = SpeciesClasses[Sp])
			{
				SP.Name = MakeUniqueObjectName(World->PersistentLevel, Cls, *FString::Printf(TEXT("EcoR10_%s_%lld"), UTF8_TO_TCHAR(S.Species[static_cast<size_t>(Sp)].Id.c_str()), Uid));
				AEcoCreatureRepresentationActor* Rep = World->SpawnActor<AEcoCreatureRepresentationActor>(Cls, FTransform(FRotator(0.0, Yaw, 0.0), Pos), SP);
				if (Rep)
				{
					Rep->SetReplicates(false);
					if (Rep->BindIdentity(kStableBase + Uid, Rep->VisualSpeciesId))
					{
						if (Rep->IdentityLabel)
						{
							Rep->IdentityLabel->SetHiddenInGame(true);
						}
						NB.Rep = Rep;
					}
					else
					{
						Rep->Destroy();
					}
				}
			}
			if (!NB.Rep.IsValid() && SphereMesh)
			{
				AActor* Ball = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Pos), SP);
				if (Ball)
				{
					UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(Ball, TEXT("Body"));
					M->SetStaticMesh(SphereMesh);
					M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					M->SetWorldScale3D(FVector(0.6));
					Ball->SetRootComponent(M);
					M->RegisterComponent();
					if (BasicMaterial)
					{
						UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(BasicMaterial, M);
						const FVis* V = FindVis(S.Species[static_cast<size_t>(Sp)].Id);
						Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(V ? V->Color : FColor::Magenta));
						M->SetMaterial(0, Mid);
					}
					Ball->SetActorLocation(Pos);
					NB.Ball = Ball;
				}
			}
			B = &S.Bodies.Add(Uid, NB);
		}
		B->bSeen = true;
		if (B->bDead)
		{
			continue;
		}
		// 속도 (cm/s)
		FVector Vel = FVector::ZeroVector;
		if (bPrev)
		{
			Vel = FVector((Wd.X[k] - S.PX[k]) * 100.0, (Wd.Y[k] - S.PY[k]) * 100.0, (Wd.Z[k] - S.PZ[k]) * 100.0) / kDecisionS;
			if (!Wd.Airborne[k] && !Wd.Swimming[k])
			{
				Vel.Z = 0.0;
			}
			// 화면에서 몸이 실제로 움직이는 빠르기 = 코어 속도 × 데모 빠르기 (2 배속이면 다리 · 날개도 2 배로 — 안 곱하면 몸만 미끄러짐)
			Vel *= FMath::Max(0.0f, EcoR10DemoImpl::CVarSpeed.GetValueOnGameThread());
		}
		const int32 A = Wd.Action[k];
		const FVis* V = FindVis(S.Species[static_cast<size_t>(Sp)].Id);
		EEcoSpeciesActivity Act = EEcoSpeciesActivity::Vigilant;
		if (Now < B->AttackUntil)
		{
			Act = EEcoSpeciesActivity::Attack;
		}
		else if (Wd.Airborne[k])
		{
			Act = A == EcoR10::ActDown ? EEcoSpeciesActivity::Land : EEcoSpeciesActivity::Fly;
		}
		else if (Wd.Swimming[k])
		{
			Act = EEcoSpeciesActivity::Swim;
		}
		else if (A == EcoR10::ActEat)
		{
			Act = (V && V->bMeat) ? EEcoSpeciesActivity::Eat : EEcoSpeciesActivity::Graze;
		}
		else if (A == EcoR10::ActBurst)
		{
			Act = EEcoSpeciesActivity::Pounce;
		}
		else if (A >= EcoR10::ActFast0 && A < EcoR10::ActFast0 + 8)
		{
			Act = EEcoSpeciesActivity::Travel;
		}
		else if (A >= EcoR10::ActSlow0 && A < EcoR10::ActSlow0 + 8)
		{
			Act = EEcoSpeciesActivity::Wander;
		}
		else if (A == EcoR10::ActHide)
		{
			Act = EEcoSpeciesActivity::ShelterHold;
		}
		else if (A == EcoR10::ActUp)
		{
			Act = EEcoSpeciesActivity::Takeoff;
		}
		if (AEcoCreatureRepresentationActor* Rep = B->Rep.Get())
		{
			FEcoCreatureVisualState Vs;
			Vs.StableAgentId = kStableBase + Uid;
			Vs.SpeciesId = Rep->VisualSpeciesId;
			Vs.RegionId = kRegion;
			Vs.Sequence = ++B->Sequence;
			Vs.WorldTime = Now;
			Vs.Position = Pos;
			Vs.Velocity = Vel;
			Vs.bAlive = true;
			Vs.BodyScale = 1.0f;
			Vs.Maturity = 1.0f;
			Vs.CoatTone = 0.5f;
			const float Hp = static_cast<float>(FMath::Clamp(Wd.Hp[k], 0.0, 1.0));
			Vs.bHasVitals = Hp < 0.999f;
			Vs.NormalizedHealth = Hp;
			Vs.NormalizedEnergy = static_cast<float>(FMath::Clamp(Wd.E[k], 0.0, 1.0));
			Vs.bEating = A == EcoR10::ActEat;
			Vs.bPursuingPrey = A == EcoR10::ActBurst;
			Vs.Activity = Act;
			Vs.FocusYawDegrees = static_cast<float>(Yaw);
			Vs.bDiscontinuity = B->bSnap;
			B->bSnap = false;
			Rep->ConsumeVisualState(Vs, DeltaTime);
		}
		else if (AActor* Ball = B->Ball.Get())
		{
			Ball->SetActorLocationAndRotation(Pos + FVector(0, 0, 30.0), FRotator(0.0, Yaw, 0.0));
		}
	}
	// 죽은 몸 (사체로 잠깐) · 사라진 몸
	TArray<int64> Gone;
	for (TPair<int64, FEcoR10Body>& P : S.Bodies)
	{
		FEcoR10Body& B = P.Value;
		if (B.bDead)
		{
			if (Now >= B.RemoveAt)
			{
				Gone.Add(P.Key);
				continue;
			}
			if (AEcoCreatureRepresentationActor* Rep = B.Rep.Get())
			{
				FEcoCreatureVisualState Vs;
				Vs.StableAgentId = kStableBase + P.Key;
				Vs.SpeciesId = Rep->VisualSpeciesId;
				Vs.RegionId = kRegion;
				Vs.Sequence = ++B.Sequence;
				Vs.WorldTime = Now;
				Vs.Position = B.Corpse;
				Vs.bAlive = false;
				Vs.Activity = Now - B.DeadAt > 1.5 ? EEcoSpeciesActivity::CorpseSettled : EEcoSpeciesActivity::Hold;
				Vs.FocusYawDegrees = B.CorpseYaw;
				Rep->ConsumeVisualState(Vs, DeltaTime);
			}
			else if (AActor* Ball = B.Ball.Get())
			{
				Ball->SetActorScale3D(FVector(0.6, 0.6, 0.2));
			}
			continue;
		}
		if (!B.bSeen)
		{
			Gone.Add(P.Key);   // 죽음 사건 없이 사라짐 (다시 남 자리 바뀜 등)
		}
	}
	for (int64 Id : Gone)
	{
		if (FEcoR10Body* B = S.Bodies.Find(Id))
		{
			if (AActor* A = B->Rep.Get())
			{
				A->Destroy();
			}
			if (AActor* A = B->Ball.Get())
			{
				A->Destroy();
			}
		}
		S.Bodies.Remove(Id);
	}
}

void UEcoR10DemoSubsystem::HideOthers()
{
	FEcoR10DemoState& S = *State;
	TSet<const AActor*> Mine;
	for (const TPair<int64, FEcoR10Body>& P : S.Bodies)
	{
		if (const AActor* A = P.Value.Rep.Get())
		{
			Mine.Add(A);
		}
	}
	for (TActorIterator<AEcoCreatureRepresentationActor> It(GetWorld()); It; ++It)
	{
		if (!Mine.Contains(*It) && !It->IsHidden())
		{
			It->SetActorHiddenInGame(true);
			S.Hidden.Add(*It);
		}
	}
}

// -----------------------------------------------------------------------------
// 카메라·키
// -----------------------------------------------------------------------------

void UEcoR10DemoSubsystem::PickSubject(int32 Species, int32 Dir)
{
	FEcoR10DemoState& S = *State;
	const EcoR10::FWorld& Wd = S.World;
	const int32 NS = static_cast<int32>(S.Species.size());
	if (NS <= 0)
	{
		return;
	}
	auto AliveOf = [&Wd](int32 Sp)
	{
		TArray<int32> Out;
		for (int32 i = 0; i < Wd.NumSlots(); ++i)
		{
			if (Wd.Alive[static_cast<size_t>(i)] && Wd.Sp[static_cast<size_t>(i)] == Sp)
			{
				Out.Add(i);
			}
		}
		return Out;
	};
	// 종 바꾸기 (Species < 0 이면 지금 종에서 Dir 만큼, 산 개체가 있는 종으로)
	int32 Sp = S.CamSpecies;
	for (int32 t = 0; t < NS; ++t)
	{
		Sp = ((Sp < 0 ? (Dir > 0 ? -1 : 0) : Sp) + (Dir > 0 ? 1 : NS - 1)) % NS;
		if (AliveOf(Sp).Num() > 0)
		{
			break;
		}
	}
	S.CamSpecies = Sp;
	const TArray<int32> L = AliveOf(Sp);
	S.CamUid = L.IsEmpty() ? 0 : Wd.Uid[static_cast<size_t>(L[0])];
	if (S.bCamActive)
	{
		// 촬영용: 그 종에서 지금 가장 빨리 움직이는 개체 (제자리에서 먹기만 하는 개체보다 행동이 보이게)
		double Best = -1.0;
		for (const int32 i : L)
		{
			if (Wd.Speed[static_cast<size_t>(i)] > Best)
			{
				Best = Wd.Speed[static_cast<size_t>(i)];
				S.CamUid = Wd.Uid[static_cast<size_t>(i)];
			}
		}
	}
	S.bTop = false;
	S.bFree = false;
	S.CamLostAt = -1.0;
	(void)Species;
}

void UEcoR10DemoSubsystem::HandleKeys()
{
	FEcoR10DemoState& S = *State;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC)
	{
		return;
	}
	const EcoR10::FWorld& Wd = S.World;
	if (PC->WasInputKeyJustPressed(EKeys::N))
	{
		PickSubject(-1, 1);
	}
	if (PC->WasInputKeyJustPressed(EKeys::P))
	{
		PickSubject(-1, -1);
	}
	if (PC->WasInputKeyJustPressed(EKeys::Period) || PC->WasInputKeyJustPressed(EKeys::Comma))
	{
		const int32 Dir = PC->WasInputKeyJustPressed(EKeys::Period) ? 1 : -1;
		TArray<int32> L;
		int32 Cur = -1;
		for (int32 i = 0; i < Wd.NumSlots(); ++i)
		{
			if (Wd.Alive[static_cast<size_t>(i)] && Wd.Sp[static_cast<size_t>(i)] == S.CamSpecies)
			{
				if (Wd.Uid[static_cast<size_t>(i)] == S.CamUid)
				{
					Cur = L.Num();
				}
				L.Add(i);
			}
		}
		if (!L.IsEmpty())
		{
			const int32 Next = ((Cur < 0 ? 0 : Cur) + Dir + L.Num()) % L.Num();
			S.CamUid = Wd.Uid[static_cast<size_t>(L[Next])];
		}
	}
	if (PC->WasInputKeyJustPressed(EKeys::T))
	{
		S.bTop = !S.bTop;
		S.bFree = false;
	}
	if (PC->WasInputKeyJustPressed(EKeys::F))
	{
		S.bFree = !S.bFree;
		if (S.bFree)
		{
			if (APawn* Pawn = PC->GetPawn())
			{
				PC->SetViewTarget(Pawn);
			}
		}
	}
	if (PC->WasInputKeyJustPressed(EKeys::H))
	{
		S.bShowText = !S.bShowText;
	}
	if (PC->WasInputKeyJustPressed(EKeys::Hyphen))
	{
		S.Zoom = FMath::Clamp(S.Zoom * 1.25, 0.3, 6.0);
	}
	if (PC->WasInputKeyJustPressed(EKeys::Equals))
	{
		S.Zoom = FMath::Clamp(S.Zoom / 1.25, 0.3, 6.0);
	}
}

void UEcoR10DemoSubsystem::UpdateCamera(float DeltaTime)
{
	FEcoR10DemoState& S = *State;
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	if (S.bFree || !PC)
	{
		return;
	}
	if (!IsValid(Camera))
	{
		FActorSpawnParameters SP;
		SP.ObjectFlags |= RF_Transient;
		Camera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, SP);
		if (!Camera)
		{
			return;
		}
		Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		Camera->GetCameraComponent()->SetFieldOfView(70.0f);
		Camera->GetCameraComponent()->PostProcessSettings.bOverride_MotionBlurAmount = true;   // 대상 바꿀 때 끊어 옮겨 번지지 않게
		Camera->GetCameraComponent()->PostProcessSettings.MotionBlurAmount = 0.0f;
		SpawnedActors.Add(Camera);
	}
	if (PC->GetViewTarget() != Camera)
	{
		PC->SetViewTarget(Camera);
	}
	const EcoR10::FWorld& Wd = S.World;
	const double Now = World->GetTimeSeconds();
	const double Alpha = FMath::Clamp(S.Acc / EcoR10DemoImpl::kDecisionS, 0.0, 1.0);
	FVector Want;
	FRotator Rot;
	if (S.bTop)
	{
		const double Side = S.AreaM * 100.0;
		Want = FVector(S.X0 + 0.5 * Side, S.Y0 + 0.5 * Side, S.Z0 + 0.9 * Side * S.Zoom);
		Rot = FRotator(-89.0, 0.0, 0.0);
		Camera->SetActorLocationAndRotation(Want, Rot);
		return;
	}
	// 대상 따라가기 (죽거나 사라지면 2 초 뒤 같은 종 가까운 개체)
	int32 Slot = -1;
	for (int32 i = 0; i < Wd.NumSlots(); ++i)
	{
		if (Wd.Alive[static_cast<size_t>(i)] && Wd.Uid[static_cast<size_t>(i)] == S.CamUid)
		{
			Slot = i;
			break;
		}
	}
	if (Slot < 0)
	{
		if (S.CamLostAt < 0.0)
		{
			S.CamLostAt = Now;
		}
		if (Now - S.CamLostAt > 2.0)
		{
			double Best = TNumericLimits<double>::Max();
			for (int32 i = 0; i < Wd.NumSlots(); ++i)
			{
				if (Wd.Alive[static_cast<size_t>(i)] && Wd.Sp[static_cast<size_t>(i)] == S.CamSpecies)
				{
					const double D = FVector::DistSquared(BodyLocation(i, Alpha), S.CamFocus);
					if (D < Best)
					{
						Best = D;
						Slot = i;
					}
				}
			}
			if (Slot < 0)
			{
				PickSubject(-1, 1);
				return;
			}
			S.CamUid = Wd.Uid[static_cast<size_t>(Slot)];
			S.CamLostAt = -1.0;
		}
	}
	else
	{
		S.CamLostAt = -1.0;
	}
	double SizeK = 1.0;
	if (S.bCamBySize && Slot >= 0)
	{
		const int32 Sp = Wd.Sp[static_cast<size_t>(Slot)];
		if (Sp >= 0 && Sp < static_cast<int32>(S.Species.size()))
		{
			SizeK = FMath::Clamp(S.Species[static_cast<size_t>(Sp)].RadiusM / 0.45, 0.22, 1.8);
		}
	}
	const FVector Focus = Slot >= 0 ? BodyLocation(Slot, Alpha) + FVector(0, 0, 60.0 * SizeK) : S.CamFocus;
	const double Blend = 1.0 - FMath::Exp(-6.0 * DeltaTime);
	S.CamFocus = S.CamFocus.IsZero() ? Focus : FMath::Lerp(S.CamFocus, Focus, Blend);
	if (Slot >= 0)
	{
		const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Wd.Hy[static_cast<size_t>(Slot)], Wd.Hx[static_cast<size_t>(Slot)]));
		S.CamYaw = S.CamYaw + FMath::FindDeltaAngleDegrees(S.CamYaw, Yaw) * (1.0 - FMath::Exp(-1.5 * DeltaTime));
	}
	const double Dist = 900.0 * S.Zoom * SizeK;
	const FRotator R(-25.0, S.CamYaw + 30.0, 0.0);
	FVector Eye = S.CamFocus - R.Vector() * Dist;
	const double G = GroundCm(Eye.X, Eye.Y, Eye.Z - 1000.0);
	Eye.Z = FMath::Max(Eye.Z, G + 150.0);
	Camera->SetActorLocationAndRotation(Eye, (S.CamFocus - Eye).Rotation());
}

// -----------------------------------------------------------------------------
// 녹화·글
// -----------------------------------------------------------------------------

void UEcoR10DemoSubsystem::TickCapture(float DeltaTime)
{
	FEcoR10DemoState& S = *State;
	if (S.CaptureDir.IsEmpty() || S.bCaptureDone || S.CaptureSeconds <= 0.0f)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (S.CaptureClock < 0.0)
	{
		if (Now - S.RunningSince < 3.0)
		{
			return;
		}
		// 정한 시뮬 시각에 녹화 (두 판 맞춤) — 그 8 초 전에 따라갈 개체를 정해 카메라가 미리 가 있게
		const double SimNow = S.Decisions * EcoR10DemoImpl::kDecisionS;
		if (S.CaptureAtSim >= 0.0)
		{
			const EcoR10::FWorld& W0 = S.World;
			if (S.CamUidWant > 0 && S.CamUid != S.CamUidWant)
			{
				for (int32 i = 0; i < W0.NumSlots(); ++i)
				{
					if (W0.Alive[static_cast<size_t>(i)] && W0.Uid[static_cast<size_t>(i)] == S.CamUidWant)
					{
						S.CamUid = S.CamUidWant;
						S.CamSpecies = W0.Sp[static_cast<size_t>(i)];
						S.CamLostAt = -1.0;
						break;
					}
				}
			}
			else if (S.CamUidWant <= 0 && S.bCamHungry && !S.bHungryPicked && S.CamSpecies >= 0 && SimNow >= S.CaptureAtSim - 8.0)
			{
				int32 Best = -1;
				for (int32 i = 0; i < W0.NumSlots(); ++i)
				{
					const size_t k = static_cast<size_t>(i);
					if (W0.Alive[k] && W0.Sp[k] == S.CamSpecies && (Best < 0 || W0.E[k] < W0.E[static_cast<size_t>(Best)]))
					{
						Best = i;
					}
				}
				if (Best >= 0)
				{
					S.CamUid = W0.Uid[static_cast<size_t>(Best)];
					S.CamLostAt = -1.0;
					S.bHungryPicked = true;
					UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] 녹화 전: 기운이 가장 낮은 개체를 따라감 — #%lld 기운 %.2f (시뮬 %.1f 초)"), S.CamUid, W0.E[static_cast<size_t>(Best)], SimNow);
				}
			}
			if (SimNow < S.CaptureAtSim)
			{
				return;
			}
		}
		const int32 Jobs = GShaderCompilingManager ? GShaderCompilingManager->GetNumRemainingJobs() : 0;
		if (Jobs > 0 && Now - S.RunningSince < 90.0)
		{
			if (!S.bShaderWaitLogged)
			{
				UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] 녹화 전 셰이더 컴파일 기다림 — 남은 일 %d"), Jobs);
				S.bShaderWaitLogged = true;
			}
			return;
		}
		IStreamingManager::Get().StreamAllResources(5.0f);
		S.CaptureClock = 0.0;
		IFileManager::Get().MakeDirectory(*S.CaptureDir, true);
		UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] 녹화 시작 → %s (%.0f fps, %.1f 초)"), *S.CaptureDir, S.CaptureFps, S.CaptureSeconds);
		const EcoR10::FWorld& Wd = S.World;
		if (S.bCamHungry && S.CamSpecies >= 0 && !S.bHungryPicked && S.CamUidWant <= 0)
		{
			// 따라갈 종에서 기운이 가장 낮은 개체 (굶주림 · 먹이 찾기를 보이려고)
			int32 Best = -1;
			for (int32 i = 0; i < Wd.NumSlots(); ++i)
			{
				const size_t k = static_cast<size_t>(i);
				if (Wd.Alive[k] && Wd.Sp[k] == S.CamSpecies && (Best < 0 || Wd.E[k] < Wd.E[static_cast<size_t>(Best)]))
				{
					Best = i;
				}
			}
			if (Best >= 0)
			{
				S.CamUid = Wd.Uid[static_cast<size_t>(Best)];
				S.CamLostAt = -1.0;
				UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] 녹화: 기운이 가장 낮은 개체를 따라감 — #%lld 기운 %.2f"), S.CamUid, Wd.E[static_cast<size_t>(Best)]);
			}
		}
		S.CaptureCsv = FPaths::Combine(S.CaptureDir, TEXT("frames.csv"));
		// 몸 애니메이션 점검 (종마다 한 마리): 붙은 애니메이션 클래스 · 그래프가 있는 BP 클래스인가 · 메시 · 자세 프로필
		{
			TSet<int32> Seen;
			for (const TPair<int64, FEcoR10Body>& P : S.Bodies)
			{
				const AEcoCreatureRepresentationActor* Rep = P.Value.Rep.Get();
				if (!Rep || Seen.Contains(P.Value.Species))
				{
					continue;
				}
				Seen.Add(P.Value.Species);
				S.DiagUid.Add(P.Key);
				S.DiagSig.Add(0.0);
				S.DiagChg.Add(0);
				S.DiagMov.Add(0);
				const USkeletalMeshComponent* M = Rep->CreatureMesh;
				const UAnimInstance* AI = M ? M->GetAnimInstance() : nullptr;
				UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] 몸 점검 %s: BP %s · 메시 %s · 모드 %d · 애니 %s (네이티브 %d) · 행동 애니 %s · 프로필 %s (유효 %d) · 보임 %d · 어린 몸 보임 %d · 틱 %d · 멈춤 %d · 뼈 %d"),
					UTF8_TO_TCHAR(S.Species[static_cast<size_t>(P.Value.Species)].Id.c_str()), *GetNameSafe(Rep->GetClass()),
					*GetNameSafe(M ? M->GetSkeletalMeshAsset() : nullptr), M ? static_cast<int32>(M->GetAnimationMode()) : -1,
					*GetNameSafe(AI ? AI->GetClass() : nullptr), AI ? static_cast<int32>(AI->GetClass()->HasAnyClassFlags(CLASS_Native)) : -1,
					*GetNameSafe(Rep->BehaviorAnimationClass.Get()), *GetNameSafe(Rep->AnimationProfile.Get()),
					Rep->AnimationProfile ? static_cast<int32>(Rep->AnimationProfile->IsValidProfile()) : -1,
					M ? static_cast<int32>(M->IsVisible()) : -1, Rep->ImmatureMesh ? static_cast<int32>(Rep->ImmatureMesh->IsVisible()) : -1,
					M ? static_cast<int32>(M->IsComponentTickEnabled()) : -1, M ? static_cast<int32>(M->bPauseAnims) : -1,
					M ? M->GetNumComponentSpaceTransforms() : -1);
			}
		}
		FFileHelper::SaveStringToFile(TEXT("frame,sim_s,species,uid,alive,action,energy,hp,air,swim,eat_steps,bit,got_bit,died,sp_bitten,sp_starved,sp_bites,sp_births,speed_mps,vis_speed,dir_deg,anim_idx,anim_speed,uro,other,bone_sig,env,sensed,brain_set,food_ratio,hunter_ratio,prey_dead,hunter_dead,hunters_alive,prey_alive,prey_eating,prey_hiding,starved_all\n"),
									  *S.CaptureCsv, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		S.SubjAct = -1;
		S.SubjEat = S.SubjBit = S.SubjGotBit = S.SubjDied = 0;
	}
	else
	{
		S.CaptureClock += DeltaTime;
	}
	const int32 Due = FMath::FloorToInt32(S.CaptureClock * S.CaptureFps) + 1;
	if (S.CaptureFrames < Due)
	{
		// 파일 이름에 카메라가 따라가는 종 (영상 자막용): f_00012_wolf.png
		const FString Who = (S.CamSpecies >= 0 && S.CamSpecies < static_cast<int32>(S.Species.size()) && !S.bTop && !S.bFree)
			? FString(TEXT("_")) + UTF8_TO_TCHAR(S.Species[static_cast<size_t>(S.CamSpecies)].Id.c_str()) : FString();
		FScreenshotRequest::RequestScreenshot(FPaths::Combine(S.CaptureDir, FString::Printf(TEXT("f_%05d%s.png"), S.CaptureFrames, *Who)), /*bShowUI*/ true, false);
		WriteCaptureRow();
		++S.CaptureFrames;
	}
	if (S.CaptureClock >= S.CaptureSeconds)
	{
		S.bCaptureDone = true;
		for (int32 d = 0; d < S.DiagUid.Num(); ++d)
		{
			const FEcoR10Body* B = S.Bodies.Find(S.DiagUid[d]);
			UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] 뼈 점검 %s #%lld: 움직인 프레임 %d · 뼈 자세가 바뀐 프레임 %d / %d"),
				B ? UTF8_TO_TCHAR(S.Species[static_cast<size_t>(B->Species)].Id.c_str()) : TEXT("-"), S.DiagUid[d], S.DiagMov[d], S.DiagChg[d], S.CaptureFrames - 1);
		}
		LogSummary(TEXT("녹화 끝"));
		UE_LOG(LogEcoR10Demo, Log, TEXT("[EcoR10Demo] 녹화 끝 — 프레임 %d → %s"), S.CaptureFrames, *S.CaptureDir);
		S.QuitCountdown = 30;
	}
}

// 녹화 프레임 한 장에 frames.csv 한 줄: 따라가는 개체 상태 + 앞 프레임 뒤로 그 개체가 한 일 + 그 종 누적 집계
void UEcoR10DemoSubsystem::WriteCaptureRow()
{
	FEcoR10DemoState& S = *State;
	if (S.CaptureCsv.IsEmpty())
	{
		return;
	}
	const EcoR10::FWorld& Wd = S.World;
	int32 Slot = -1;
	for (int32 i = 0; i < Wd.NumSlots(); ++i)
	{
		if (Wd.Uid[static_cast<size_t>(i)] == S.CamUid)
		{
			Slot = i;
			break;
		}
	}
	const size_t k = static_cast<size_t>(FMath::Max(Slot, 0));
	const int32 Sp = S.CamSpecies;
	const bool bSp = Sp >= 0 && Sp < static_cast<int32>(S.Species.size());
	const FString SpId = bSp ? FString(UTF8_TO_TCHAR(S.Species[static_cast<size_t>(Sp)].Id.c_str())) : FString(TEXT("-"));
	// 표현 몸 진단: 몸이 받은 속도 · 몸 방향과 움직이는 방향의 차이 · 애니메이션이 고른 자세 · 다리 속도 · URO
	float VisSpeed = -1.f, DirDeg = 0.f, AnimSpeed = -1.f;
	int32 AnimIdx = -1, Uro = -1;
	double BoneSig = 0.0;   // 뼈 자세 지문: 프레임마다 바뀌면 다리가 실제로 움직이는 것
	if (const FEcoR10Body* B = S.Bodies.Find(S.CamUid))
	{
		if (const AEcoCreatureRepresentationActor* Rep = B->Rep.Get())
		{
			VisSpeed = Rep->VisualState.Velocity.Size2D();
			DirDeg = Rep->DirectionDegrees;
			if (const USkeletalMeshComponent* Mesh = Rep->FindComponentByClass<USkeletalMeshComponent>())
			{
				Uro = Mesh->ShouldUseUpdateRateOptimizations() && Mesh->AnimUpdateRateParams ? Mesh->AnimUpdateRateParams->UpdateRate : 0;
				const TArray<FTransform>& Cs = Mesh->GetComponentSpaceTransforms();
				for (int32 i = 0; i < Cs.Num(); ++i)
				{
					const FVector L = Cs[i].GetLocation();
					BoneSig += (L.X + 2.0 * L.Y + 3.0 * L.Z) * static_cast<double>(1 + i % 7);
				}
				if (const UEcoCreatureAnimInstance* Anim = Cast<UEcoCreatureAnimInstance>(Mesh->GetAnimInstance()))
				{
					AnimIdx = Anim->AnimationIndex;
					AnimSpeed = Anim->SpeedCmPerSecond;
				}
				else
				{
					AnimIdx = -2;   // 행동 애니메이션 인스턴스가 아님 (단일 노드 등)
				}
			}
		}
	}
	for (int32 d = 0; d < S.DiagUid.Num(); ++d)
	{
		const FEcoR10Body* B = S.Bodies.Find(S.DiagUid[d]);
		const AEcoCreatureRepresentationActor* Rep = B ? B->Rep.Get() : nullptr;
		if (!Rep || !Rep->CreatureMesh)
		{
			continue;
		}
		double Sig = 0.0;
		const TArray<FTransform>& Cs = Rep->CreatureMesh->GetComponentSpaceTransforms();
		for (int32 i = 0; i < Cs.Num(); ++i)
		{
			const FVector L = Cs[i].GetLocation();
			Sig += (L.X + 2.0 * L.Y + 3.0 * L.Z) * static_cast<double>(1 + i % 7);
		}
		if (S.CaptureFrames > 0)
		{
			S.DiagChg[d] += FMath::Abs(Sig - S.DiagSig[d]) > 1.0 ? 1 : 0;
			S.DiagMov[d] += Rep->VisualState.Velocity.Size2D() > 30.0 ? 1 : 0;
		}
		S.DiagSig[d] = Sig;
	}
	// 무리 합 (영상 숫자): 먹잇감(사냥꾼 아닌 종) · 사냥꾼 누적 죽음, 산 사냥꾼
	int32 PreyDead = 0, HunterDead = 0, HuntersAlive = 0, PreyAlive = 0, PreyEating = 0, PreyHiding = 0, StarvedAll = 0;
	for (int32 q = 0; q < static_cast<int32>(S.Species.size()) && q < static_cast<int32>(S.IsHunter.size()); ++q)
	{
		const int32 D = S.DeathBy[0][q] + S.DeathBy[1][q] + S.DeathBy[2][q] + S.DeathBy[3][q];
		(S.IsHunter[static_cast<size_t>(q)] ? HunterDead : PreyDead) += D;
		StarvedAll += S.DeathBy[2][q];
	}
	for (int32 i = 0; i < Wd.NumSlots(); ++i)
	{
		const int SpI = Wd.Sp[static_cast<size_t>(i)];
		HuntersAlive += (Wd.Alive[static_cast<size_t>(i)] && SpI >= 0 && SpI < static_cast<int>(S.IsHunter.size()) && S.IsHunter[static_cast<size_t>(SpI)]) ? 1 : 0;
		// 먹잇감 무리 지금 상태: 먹는 중 = 먹기를 골랐고 기운이 실제로 오름 · 숨음 = 숨기를 고름
		if (Wd.Alive[static_cast<size_t>(i)] && SpI >= 0 && SpI < static_cast<int>(S.IsHunter.size()) && !S.IsHunter[static_cast<size_t>(SpI)])
		{
			const size_t ii = static_cast<size_t>(i);
			++PreyAlive;
			PreyEating += (Wd.Action[ii] == EcoR10::ActEat && ii < S.PE.size() && Wd.E[ii] > S.PE[ii] + 1e-6) ? 1 : 0;
			PreyHiding += Wd.Action[ii] == EcoR10::ActHide ? 1 : 0;
		}
	}
	const bool bOther = S.SubjOther >= 0 && S.SubjOther < static_cast<int32>(S.Species.size());
	const FString Other = bOther ? FString(UTF8_TO_TCHAR(S.Species[static_cast<size_t>(S.SubjOther)].Id.c_str())) : FString(TEXT("-"));
	const FString Line = FString::Printf(TEXT("%d,%.2f,%s,%lld,%d,%d,%.4f,%.4f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.3f,%.1f,%.1f,%d,%.1f,%d,%s,%.2f,%s,%s,%s,%.3f,%.3f,%d,%d,%d,%d,%d,%d,%d\n"),
		S.CaptureFrames, S.Decisions * EcoR10DemoImpl::kDecisionS, *SpId, S.CamUid,
		Slot >= 0 ? static_cast<int32>(Wd.Alive[k]) : 0, S.SubjAct,
		Slot >= 0 ? Wd.E[k] : 0.0, Slot >= 0 ? Wd.Hp[k] : 0.0,
		Slot >= 0 ? static_cast<int32>(Wd.Airborne[k]) : 0, Slot >= 0 ? static_cast<int32>(Wd.Swimming[k]) : 0,
		S.SubjEat, S.SubjBit, S.SubjGotBit, S.SubjDied,
		bSp ? S.DeathBy[1][Sp] : 0, bSp ? S.DeathBy[2][Sp] : 0, bSp ? S.Bites[Sp] : 0, bSp ? S.Births[Sp] : 0,
		Slot >= 0 ? Wd.Speed[k] : 0.0, VisSpeed, DirDeg, AnimIdx, AnimSpeed, Uro, *Other, BoneSig, *S.EnvNow, *S.Sensed, *S.BrainSet, S.FoodRatio, S.HunterRatio, PreyDead, HunterDead, HuntersAlive, PreyAlive, PreyEating, PreyHiding, StarvedAll);
	FFileHelper::SaveStringToFile(Line, *S.CaptureCsv, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	S.SubjEat = S.SubjBit = S.SubjGotBit = S.SubjDied = 0;
	S.SubjOther = -1;
}

void UEcoR10DemoSubsystem::DrawOverlay(UCanvas* Canvas, APlayerController* PC)
{
	if (!State || !Canvas || State->Phase != FEcoR10DemoState::EPhase::Running || !State->bShowText || PC == nullptr || PC->GetWorld() != GetWorld())
	{
		return;
	}
	FEcoR10DemoState& S = *State;
	const EcoR10::FWorld& Wd = S.World;
	UFont* Font = GEngine->GetSmallFont();
	TArray<FString> Lines;
	int32 Total = 0;
	const int32 NS = static_cast<int32>(S.Species.size());
	TArray<int32> Alive;
	Alive.Init(0, NS);
	for (int32 i = 0; i < Wd.NumSlots(); ++i)
	{
		if (Wd.Alive[static_cast<size_t>(i)] && Wd.Sp[static_cast<size_t>(i)] >= 0 && Wd.Sp[static_cast<size_t>(i)] < NS)
		{
			++Alive[Wd.Sp[static_cast<size_t>(i)]];
			++Total;
		}
	}
	Lines.Add(TEXT("R10 — 파이썬에서 배운 두뇌를 언리얼 C++ 로 실시간 추론 (확률 뽑기)"));
	Lines.Add(FString::Printf(TEXT("결정 %lld · %.0f 초 · 산 %d · 영역 %d m"), S.Decisions, S.Decisions * EcoR10DemoImpl::kDecisionS, Total, S.AreaM));
	Lines.Add(FString::Printf(TEXT("환경 %s · 감지 %s (먹이 %.0f %% · 사냥꾼 %.1f 배) · 두뇌 %s%s"), EcoR10DemoImpl::EnvKo(S.EnvNow), EcoR10DemoImpl::EnvKo(S.Sensed),
							  100.0 * S.FoodRatio, S.HunterRatio, EcoR10DemoImpl::EnvKo(S.BrainSet), S.bAdapt ? TEXT("") : TEXT(" (교체 끔)")));
	for (int32 k = 0; k < NS; ++k)
	{
		Lines.Add(FString::Printf(TEXT("%s%s %d  죽음 물림 %d 굶음 %d 물 %d  남 %d"), k == S.CamSpecies ? TEXT("> ") : TEXT("  "),
								  UTF8_TO_TCHAR(S.Species[static_cast<size_t>(k)].Id.c_str()), Alive[k], S.DeathBy[1][k], S.DeathBy[2][k], S.DeathBy[3][k],
								  S.Births[k]));
	}
	for (int32 i = 0; i < Wd.NumSlots(); ++i)
	{
		if (Wd.Alive[static_cast<size_t>(i)] && Wd.Uid[static_cast<size_t>(i)] == S.CamUid)
		{
			Lines.Add(FString::Printf(TEXT("카메라: %s #%lld · %s · 기운 %.2f · 체력 %.2f%s%s"), UTF8_TO_TCHAR(S.Species[static_cast<size_t>(Wd.Sp[static_cast<size_t>(i)])].Id.c_str()),
									  S.CamUid, EcoR10DemoImpl::ActionName(Wd.Action[static_cast<size_t>(i)]), Wd.E[static_cast<size_t>(i)], Wd.Hp[static_cast<size_t>(i)],
									  Wd.Airborne[static_cast<size_t>(i)] ? TEXT(" · 공중") : TEXT(""), Wd.Swimming[static_cast<size_t>(i)] ? TEXT(" · 물속") : TEXT("")));
			break;
		}
	}
	Lines.Add(TEXT("N/P 종 · , . 개체 · T 위에서 · F 자유 · - = 거리 · H 글"));
	const float Scale = FMath::Clamp(Canvas->ClipY / 1080.0f, 0.8f, 2.0f);
	const float LineH = 15.0f * Scale;
	const float BoxW = 430.0f * Scale;
	const float X = Canvas->ClipX - BoxW - 16.0f;
	float Y = 16.0f;
	FCanvasTileItem Bg(FVector2D(X - 8.0f, Y - 6.0f), FVector2D(BoxW + 16.0f, LineH * Lines.Num() + 12.0f), FLinearColor(0, 0, 0, 0.45f));
	Bg.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Bg);
	for (const FString& L : Lines)
	{
		FCanvasTextItem T(FVector2D(X, Y), FText::FromString(L), Font, FLinearColor::White);
		T.Scale = FVector2D(Scale, Scale);
		Canvas->DrawItem(T);
		Y += LineH;
	}
	// 두뇌 교체 알림 (가운데 위, 8 초)
	if (GetWorld() && GetWorld()->GetTimeSeconds() < S.NoticeUntil && !S.Notice.IsEmpty())
	{
		UFont* Big = GEngine->GetLargeFont();
		const float BS = 1.4f * Scale;
		float TW = 0.0f, TH = 0.0f;
		Canvas->TextSize(Big, S.Notice, TW, TH, BS, BS);
		const FVector2D P((Canvas->ClipX - TW) * 0.5f, 40.0f * Scale);
		FCanvasTileItem NB(P - FVector2D(18.0f, 10.0f), FVector2D(TW + 36.0f, TH + 20.0f), FLinearColor(0.0f, 0.35f, 0.32f, 0.85f));
		NB.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(NB);
		FCanvasTextItem NT(P, FText::FromString(S.Notice), Big, FLinearColor::White);
		NT.Scale = FVector2D(BS, BS);
		Canvas->DrawItem(NT);
	}
}
