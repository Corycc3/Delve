// Minimal stand-in for the Unreal Engine API surface used by Delve, for syntax/type checking only.
#pragma once
#include <memory>
#include <random>
#include <cstring>
#include <cctype>
#include <vector>
#include <deque>
#include <map>
#include <future>
#include <chrono>
#include <set>
#include <string>
#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <cstdint>
#include <algorithm>
#include <functional>
#include <initializer_list>
#include <type_traits>

#define UCLASS(...)
#define USTRUCT(...)
#define UENUM(...)
#define UPROPERTY(...)
#define UFUNCTION(...)
#define UMETA(...)
#define DELVE_API
#define TEXT(x) x
#define IMPLEMENT_PRIMARY_GAME_MODULE(a,b,c)
#define KINDA_SMALL_NUMBER (1.e-4f)
#define INDEX_NONE (-1)
#define MAX_int32 (2147483647)
#define MIN_int32 (-2147483647-1)

typedef char TCHAR;
typedef int32_t int32;
typedef uint8_t uint8;
typedef int8_t int8;
typedef uint32_t uint32;
typedef int64_t int64; typedef uint64_t uint64;
typedef int16_t int16;
typedef uint16_t uint16;

// ---------------- containers ----------------
template<int N> struct TInlineAllocator {};
template<class T> struct TDeref { static const T& Get(const T& v) { return v; } };
template<class T> struct TDeref<T*> { static T& Get(T* v) { return *v; } };

enum class EAllowShrinking { No, Yes };
#define MAX_flt 3.402823466e+38F
template<class T, class Alloc = void>
class TArray {
public:
	std::deque<T> V;
	TArray() {}
	TArray(std::initializer_list<T> L) : V(L) {}
	TArray& operator=(std::initializer_list<T> L) { V = L; return *this; }
	int32 Num() const { return (int32)V.size(); }
	int32 Add(const T& X) { V.push_back(X); return Num() - 1; }
	int32 AddUnique(const T& X) { for (int32 i = 0; i < Num(); ++i) if (V[i] == X) return i; return Add(X); }
	bool Contains(const T& X) const { for (auto& E : V) if (E == X) return true; return false; }
	bool IsValidIndex(int32 I) const { return I >= 0 && I < Num(); }
	void Reset() { V.clear(); }
	void Empty() { V.clear(); }
	void RemoveAt(int32 I, int32 Count = 1) { V.erase(V.begin() + I, V.begin() + I + Count); }
	void RemoveAtSwap(int32 I) { std::swap(V[I], V.back()); V.pop_back(); }
	void Insert(const T& X, int32 I) { V.insert(V.begin() + I, X); }
	template<class P> int32 RemoveAll(P Pred) { auto It = std::remove_if(V.begin(), V.end(), Pred); int32 n = (int32)(V.end() - It); V.erase(It, V.end()); return n; }
	int32 RemoveSingle(const T& X) { for (int32 i = 0; i < Num(); ++i) if (V[i] == X) { RemoveAt(i); return 1; } return 0; }
	void Swap(int32 A, int32 B) { std::swap(V[A], V[B]); }
	T& Last() { return V.back(); }
	const T& Last() const { return V.back(); }
	void SetNum(int32 N) { V.resize(N); }
	void Init(const T& X, int32 N) { V.assign(N, X); }
	void Reserve(int32 N) {}
	T Pop() { T X = V.back(); V.pop_back(); return X; }
	template<class... A> void Emplace(A&&... a) { V.emplace_back(std::forward<A>(a)...); }
	template<class E> T Pop(E) { return Pop(); }
	void Sort() { std::sort(V.begin(), V.end()); }
	template<class P> void Sort(P Pred) { std::sort(V.begin(), V.end(), [&](const T& A, const T& B) { return Pred(TDeref<T>::Get(A), TDeref<T>::Get(B)); }); }
	template<class P> void StableSort(P Pred) { std::stable_sort(V.begin(), V.end(), [&](const T& A, const T& B) { return Pred(TDeref<T>::Get(A), TDeref<T>::Get(B)); }); }
	T& operator[](int32 I) { return V[I]; }
	template<class K> int32 IndexOfByKey(const K& X) const { for (int32 i = 0; i < Num(); ++i) if (V[i] == X) return i; return INDEX_NONE; }
	template<class P> int32 IndexOfByPredicate(P Pred) const { for (int32 i = 0; i < Num(); ++i) if (Pred(V[i])) return i; return INDEX_NONE; }
	T& AddDefaulted_GetRef() { V.emplace_back(); return V.back(); }
	int32 AddDefaulted(int32 N = 1) { int32 Old = Num(); V.resize(Old + N); return Old; }
	int32 AddZeroed(int32 N = 1) { return AddDefaulted(N); }
	void SetNumZeroed(int32 N) { V.resize(N); }
	void SetNumUninitialized(int32 N) { V.resize(N); }
	void Append(const TArray& O) { for (auto& X : O.V) V.push_back(X); }
	int32 Remove(const T& X) { return RemoveAll([&](const T& E) { return E == X; }); }
	T* GetData() { return nullptr; }
	const T* GetData() const { return nullptr; }
	bool IsEmpty() const { return V.empty(); }
	const T& operator[](int32 I) const { return V[I]; }
	auto begin() { return V.begin(); } auto end() { return V.end(); }
	auto begin() const { return V.begin(); } auto end() const { return V.end(); }
};

template<class T> class TSet {
public:
	std::set<T> S;
	void Add(const T& X) { S.insert(X); }
	bool Contains(const T& X) const { return S.count(X) > 0; }
	void Reset() { S.clear(); }
	int32 Num() const { return (int32)S.size(); }
	TArray<T> Array() const { TArray<T> A; for (auto& X : S) A.Add(X); return A; }
	int32 Remove(const T& X) { return (int32)S.erase(X); }
	auto begin() const { return S.begin(); } auto end() const { return S.end(); }
};

template<class F> using TFunction = std::function<F>;
template<class T> typename std::remove_reference<T>::type&& MoveTemp(T&& V) { return static_cast<typename std::remove_reference<T>::type&&>(V); }
template<class K, class V> struct TPair { K Key; V Value; TPair() : Key(), Value() {} TPair(K InK, V InV) : Key(InK), Value(InV) {} };

template<class K, class V> class TMap {
public:
	std::map<K, V> M;
	void Add(const K& Key, const V& Val) { M[Key] = Val; }
	V* Find(const K& Key) { auto It = M.find(Key); return It == M.end() ? nullptr : &It->second; }
	const V* Find(const K& Key) const { auto It = M.find(Key); return It == M.end() ? nullptr : &It->second; }
	bool Contains(const K& Key) const { return M.count(Key) > 0; }
	int32 Remove(const K& Key) { return (int32)M.erase(Key); }
	void Reset() { M.clear(); }
	void Reserve(int32) {}
	V& FindOrAdd(const K& Key, const V& Default = V()) { auto It = M.find(Key); if (It == M.end()) It = M.emplace(Key, Default).first; return It->second; }
	V& FindChecked(const K& Key) { return M.at(Key); }
	V& operator[](const K& Key) { return M.at(Key); }
	const V& operator[](const K& Key) const { return M.at(Key); }
	int32 Num() const { return (int32)M.size(); }
	struct FEntry { const K& Key; V& Value; };
	struct FIter { typename std::map<K, V>::iterator It; FEntry operator*() const { return FEntry{ It->first, It->second }; } FIter& operator++() { ++It; return *this; } bool operator!=(const FIter& O) const { return It != O.It; } };
	FIter begin() { return FIter{ M.begin() }; } FIter end() { return FIter{ M.end() }; }
	struct FCIter { typename std::map<K, V>::const_iterator It; TPair<K, V> operator*() const { return TPair<K, V>(It->first, It->second); } FCIter& operator++() { ++It; return *this; } bool operator!=(const FCIter& O) const { return It != O.It; } };
	FCIter begin() const { return FCIter{ M.begin() }; } FCIter end() const { return FCIter{ M.end() }; }
};
struct FIntVector { int32 X = 0, Y = 0, Z = 0; FIntVector() {} FIntVector(int32 a, int32 b, int32 c) : X(a), Y(b), Z(c) {}
	bool operator<(const FIntVector& O) const { return X != O.X ? X < O.X : Y != O.Y ? Y < O.Y : Z < O.Z; } bool operator==(const FIntVector& O) const { return X == O.X && Y == O.Y && Z == O.Z; } };
struct FIntVector4 { int32 X = 0, Y = 0, Z = 0, W = 0; FIntVector4() {} FIntVector4(int32 a, int32 b, int32 c, int32 d) : X(a), Y(b), Z(c), W(d) {}
	bool operator<(const FIntVector4& O) const { return X != O.X ? X < O.X : Y != O.Y ? Y < O.Y : Z != O.Z ? Z < O.Z : W < O.W; } };
template<class T> using TSharedPtr = std::shared_ptr<T>;
template<class T, class... A> std::shared_ptr<T> MakeShared(A&&... a) { return std::make_shared<T>(std::forward<A>(a)...); }
struct FChar { static bool IsAlnum(char c) { return std::isalnum((unsigned char)c); } static char ToLower(char c) { return (char)std::tolower((unsigned char)c); } };
struct FLogCategoryMock {}; inline FLogCategoryMock LogTemp;
#define UE_ARRAY_COUNT(A) (int32)(sizeof(A) / sizeof((A)[0]))
#define UE_LOG(Cat, Verbosity, Fmt, ...) ((void)0)
#define ENABLE_DRAW_DEBUG 1

// ---------------- the live world (opt-in) ----------------
// Off by default: nothing spawns, time stands at 0, and every engine call below is the inert stand-in
// it always was. A test that sets MockWorld().bLive gets a small working world instead: SpawnActor
// builds the actor and calls BeginPlay, actors tick, characters walk where AddMovementInput points
// them, projectiles fly, overlaps fire, timers and lifespans run, destroyed actors leave the actor
// iterators and their weak pointers go null. See MockTickWorld at the end of this file.
class AActor;
struct FVector;
struct FMockTimer { double At = 0.0, Rate = 0.0; bool bLoop = false; std::function<void()> Fn; };
struct FMockWorldState
{
	bool bLive = false;
	double Time = 0.0;
	float Dt = 0.f;
	std::vector<AActor*> Actors;
	std::set<const void*> Dead;       // destroyed actors (kept allocated, so their addresses stay unique)
	std::map<uint64_t, FMockTimer> Timers;
	uint64_t NextTimer = 1;
	std::set<std::pair<const void*, const void*>> Overlapping;
	// Where a sweeping move may go: return false to stop it where it is (a wall, a shut gate). The test
	// that turns the world on supplies it; without one, moves always succeed.
	std::function<bool(AActor* Mover, const FVector& From, const FVector& To)> CanMove;
	// The floor's height under a spot (balconies, pits, stairs): a walking character's feet are kept on it.
	// Without one, characters keep whatever height they have.
	std::function<double(const FVector& At)> GroundZ;
};
inline FMockWorldState& MockWorld() { static FMockWorldState S; return S; }
inline bool MockIsDead(const void* P) { return P && !MockWorld().Dead.empty() && MockWorld().Dead.count(P) > 0; }

// ---------------- strings ----------------
class FString {
public:
	std::string S;
	FString() {}
	FString(const TCHAR* C) : S(C ? C : "") {}
	const TCHAR* operator*() const { return S.c_str(); }
	bool IsEmpty() const { return S.empty(); }
	void AppendChar(TCHAR C) { S.push_back(C); }
	bool Contains(const FString& O) const { return S.find(O.S) != std::string::npos; }
	// UE's StartsWith ignores case unless told otherwise.
	bool StartsWith(const TCHAR* O, int SearchCase = 1) const { std::string A = S.substr(0, std::string(O).size()), B = O; if (SearchCase != 0) { for (auto& c : A) c = (char)tolower(c); for (auto& c : B) c = (char)tolower(c); } return A.size() == B.size() && A == B; }
	bool Contains(const TCHAR* O, int SearchCase) const { return SearchCase == 0 ? S.find(O) != std::string::npos : FString(O).S.empty() || [&] { std::string A = S, B = O; for (auto& c : A) c = (char)tolower(c); for (auto& c : B) c = (char)tolower(c); return A.find(B) != std::string::npos; }(); }
	bool operator<(const FString& O) const { return S < O.S; }
	std::string::const_iterator begin() const { return S.begin(); }
	std::string::const_iterator end() const { return S.end(); }
	FString& operator+=(const FString& O) { S += O.S; return *this; }
	FString& operator+=(const TCHAR* O) { S += O; return *this; }
	FString operator+(const FString& O) const { FString R(*this); R.S += O.S; return R; }
	FString operator+(const TCHAR* O) const { FString R(*this); R.S += O; return R; }
	static FString FromInt(int32 N) { return FString(std::to_string(N).c_str()); }
	static FString SanitizeFloat(double F) { return FString(std::to_string(F).c_str()); }
	int32 Len() const { return (int32)S.size(); }
	void Reset() { S.clear(); }
	int32 ParseIntoArray(TArray<FString>& Out, const TCHAR* Delim, bool bCullEmpty = true) const;
	bool Equals(const FString& O, int = 0) const { return S == O.S; }
	bool operator==(const FString& O) const { return S == O.S; }
	bool operator!=(const FString& O) const { return S != O.S; }
	FString ToUpper() const { return *this; }
	FString Replace(const TCHAR*, const TCHAR*) const { return *this; }
	static FString Printf(const TCHAR* Fmt, ...) __attribute__((format(printf, 1, 2))) { char Buf[1024]; va_list A; va_start(A, Fmt); vsnprintf(Buf, sizeof(Buf), Fmt, A); va_end(A); return FString(Buf); }
};
inline FString operator+(const TCHAR* A, const FString& B) { return FString(A) + B; }
namespace ESearchCase { enum Type { CaseSensitive, IgnoreCase }; }
class FText { public: FString Text; FString ToString() const { return Text; } static FText FromString(const FString& S) { FText T; T.Text = S; return T; } };
class FName { public: std::string N; FName() {} FName(const TCHAR* C) : N(C ? C : "") {} explicit FName(const FString& S) : N(S.S) {} FString ToString() const { return FString(N.c_str()); }
	bool operator==(const FName& O) const { return N == O.N; } bool operator!=(const FName& O) const { return N != O.N; } bool operator<(const FName& O) const { return N < O.N; } bool IsNone() const { return N.empty(); } };

// ---------------- math ----------------
struct FRotator;
struct FVector {
	double X = 0, Y = 0, Z = 0;
	FVector() {}
	explicit FVector(double V) : X(V), Y(V), Z(V) {}
	FVector(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
	FVector operator+(const FVector& O) const { return FVector(X + O.X, Y + O.Y, Z + O.Z); }
	FVector operator-(const FVector& O) const { return FVector(X - O.X, Y - O.Y, Z - O.Z); }
	FVector operator-() const { return FVector(-X, -Y, -Z); }
	FVector operator*(double S) const { return FVector(X * S, Y * S, Z * S); }
	FVector operator/(double S) const { return FVector(X / S, Y / S, Z / S); }
	FVector& operator+=(const FVector& O) { X += O.X; Y += O.Y; Z += O.Z; return *this; }
	FVector& operator-=(const FVector& O) { X -= O.X; Y -= O.Y; Z -= O.Z; return *this; }
	FVector& operator*=(double S) { X *= S; Y *= S; Z *= S; return *this; }
	FVector operator*(const FVector& O) const { return FVector(X * O.X, Y * O.Y, Z * O.Z); }
	double Size2D() const { return std::sqrt(X * X + Y * Y); }
	bool Normalize(double Tol = 1e-8) { double S = Size(); if (S < Tol) return false; X /= S; Y /= S; Z /= S; return true; }
	double Size() const { return std::sqrt(X * X + Y * Y + Z * Z); }
	double SizeSquared() const { return X * X + Y * Y + Z * Z; }
	FVector GetSafeNormal() const { double S = Size(); return S > 1e-8 ? *this / S : FVector(); }
	FVector GetSafeNormal2D() const { FVector V(X, Y, 0); return V.GetSafeNormal(); }
	bool IsNearlyZero() const { return Size() < 1e-4; }
	FVector RotateAngleAxis(double AngleDeg, const FVector& Axis) const
	{
		// Unreal's Rodrigues form (FVector::RotateAngleAxis).
		const double R = AngleDeg * 3.14159265358979323846 / 180.0, S = std::sin(R), C = std::cos(R);
		const double XX = Axis.X * Axis.X, YY = Axis.Y * Axis.Y, ZZ = Axis.Z * Axis.Z, XY = Axis.X * Axis.Y, YZ = Axis.Y * Axis.Z, ZX = Axis.Z * Axis.X;
		const double XS = Axis.X * S, YS = Axis.Y * S, ZS = Axis.Z * S, OMC = 1.0 - C;
		return FVector((OMC * XX + C) * X + (OMC * XY - ZS) * Y + (OMC * ZX + YS) * Z,
			(OMC * XY + ZS) * X + (OMC * YY + C) * Y + (OMC * YZ - XS) * Z,
			(OMC * ZX - YS) * X + (OMC * YZ + XS) * Y + (OMC * ZZ + C) * Z);
	}
	FRotator Rotation() const;
	static double Dist2D(const FVector& A, const FVector& B) { return (FVector(A.X, A.Y, 0) - FVector(B.X, B.Y, 0)).Size(); }
	static double DistSquared2D(const FVector& A, const FVector& B) { double d = Dist2D(A, B); return d * d; }
	static double Dist(const FVector& A, const FVector& B) { return (A - B).Size(); }
	static double DotProduct(const FVector& A, const FVector& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
	static FVector CrossProduct(const FVector& A, const FVector& B) { return FVector(A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X); }
	static double DistSquared(const FVector& A, const FVector& B) { return (A - B).SizeSquared(); }
	static const FVector ZeroVector, ForwardVector, UpVector, OneVector;
};
inline const FVector FVector::ZeroVector(0, 0, 0);
inline const FVector FVector::ForwardVector(1, 0, 0);
inline const FVector FVector::UpVector(0, 0, 1);
inline const FVector FVector::OneVector(1, 1, 1);

#ifndef PI
#define PI (3.1415926535897932f)
#endif
struct FVector2D {
	bool IsNearlyZero(double Tol = 1e-4) const { return std::abs(X) <= Tol && std::abs(Y) <= Tol; } double X = 0, Y = 0; FVector2D() {} FVector2D(double a, double b) : X(a), Y(b) {} explicit FVector2D(const FVector& V) : X(V.X), Y(V.Y) {}
	static double DotProduct(const FVector2D& A, const FVector2D& B) { return A.X * B.X + A.Y * B.Y; } static double CrossProduct(const FVector2D& A, const FVector2D& B) { return A.X * B.Y - A.Y * B.X; }
	double Size() const { return std::sqrt(X * X + Y * Y); } FVector2D operator/(double S) const { return FVector2D(X / S, Y / S); } FVector2D operator*(double S) const { return FVector2D(X * S, Y * S); }
	FVector2D operator+(const FVector2D& O) const { return FVector2D(X + O.X, Y + O.Y); } FVector2D& operator+=(const FVector2D& O) { X += O.X; Y += O.Y; return *this; }
	FVector2D operator-(const FVector2D& O) const { return FVector2D(X - O.X, Y - O.Y); } FVector2D operator-() const { return FVector2D(-X, -Y); }
	bool operator==(const FVector2D& O) const { return X == O.X && Y == O.Y; } FVector2D& operator/=(double S) { X /= S; Y /= S; return *this; } FVector2D& operator*=(double S) { X *= S; Y *= S; return *this; } FVector2D& operator-=(const FVector2D& O) { X -= O.X; Y -= O.Y; return *this; }
	static double Distance(const FVector2D& A, const FVector2D& B) { return (A - B).Size(); }
	FVector2D GetSafeNormal() const { double L = Size(); return L > 1e-8 ? FVector2D(X / L, Y / L) : FVector2D(0, 0); }
	static double DistSquared(const FVector2D& A, const FVector2D& B) { FVector2D D = A - B; return D.X * D.X + D.Y * D.Y; } };
namespace Algo { template<class C> void Reverse(C& Container) { for (int32 i = 0, j = Container.Num() - 1; i < j; ++i, --j) std::swap(Container[i], Container[j]); } }
struct FVector2f {
	float X = 0, Y = 0;
	FVector2f() {} FVector2f(float a, float b) : X(a), Y(b) {}
	explicit FVector2f(const FVector2D& V) : X((float)V.X), Y((float)V.Y) {}
	FVector2f operator+(const FVector2f& O) const { return FVector2f(X + O.X, Y + O.Y); }
	FVector2f operator*(float S) const { return FVector2f(X * S, Y * S); }
	FVector2f operator-(const FVector2f& O) const { return FVector2f(X - O.X, Y - O.Y); }
	FVector2f operator-() const { return FVector2f(-X, -Y); }
	FVector2f& operator+=(const FVector2f& O) { X += O.X; Y += O.Y; return *this; }
};
enum EForceInit { ForceInit };
struct FBox2D { FVector2D Min = FVector2D(1e30, 1e30), Max = FVector2D(-1e30, -1e30); bool bIsValid = false; FBox2D() {} FBox2D(EForceInit) {} FBox2D(const FVector2D& A, const FVector2D& B) : Min(A), Max(B), bIsValid(true) {} bool IsInside(const FVector2D& P) const { return P.X > Min.X && P.X < Max.X && P.Y > Min.Y && P.Y < Max.Y; }
	FBox2D& operator+=(const FVector2D& P) { Min.X = std::min(Min.X, P.X); Min.Y = std::min(Min.Y, P.Y); Max.X = std::max(Max.X, P.X); Max.Y = std::max(Max.Y, P.Y); bIsValid = true; return *this; }
	FVector2D GetSize() const { return Max - Min; } FVector2D GetCenter() const { return FVector2D((Min.X + Max.X) * 0.5, (Min.Y + Max.Y) * 0.5); } };
struct FBox2f { FVector2f Min, Max; FBox2f() {} FBox2f(const FVector2f& A, const FVector2f& B) : Min(A), Max(B) {}
	FVector2f GetCenter() const { return (Min + Max) * 0.5f; } FVector2f GetSize() const { return Max - Min; } };

struct FRotator {
	double Pitch = 0, Yaw = 0, Roll = 0;
	FRotator() {}
	FRotator(double P, double Y, double R) : Pitch(P), Yaw(Y), Roll(R) {}
	FVector RotateVector(const FVector& V) const { return V; }
	FVector UnrotateVector(const FVector& V) const { return V; }
	FRotator operator*(double S) const { return FRotator(Pitch * S, Yaw * S, Roll * S); }
	FRotator operator+(const FRotator& O) const { return FRotator(Pitch + O.Pitch, Yaw + O.Yaw, Roll + O.Roll); }
	FRotator operator-(const FRotator& O) const { return FRotator(Pitch - O.Pitch, Yaw - O.Yaw, Roll - O.Roll); }
	FVector Vector() const
	{
		const double P = Pitch * 3.14159265358979323846 / 180.0, Y = Yaw * 3.14159265358979323846 / 180.0;
		return FVector(std::cos(P) * std::cos(Y), std::cos(P) * std::sin(Y), std::sin(P));
	}
	static double NormalizeAxis(double A) { A = std::fmod(A, 360.0); if (A < 0.0) A += 360.0; if (A > 180.0) A -= 360.0; return A; }
	static const FRotator ZeroRotator;
};
inline const FRotator FRotator::ZeroRotator(0, 0, 0);
inline FRotator FVector::Rotation() const
{
	// Unreal's FVector::Rotation: yaw and pitch, no roll.
	return FRotator(std::atan2(Z, std::sqrt(X * X + Y * Y)) * 180.0 / 3.14159265358979323846, std::atan2(Y, X) * 180.0 / 3.14159265358979323846, 0.0);
}

namespace EAxis { enum Type { X, Y, Z }; }
struct FMatrix { FRotator Rotator() const { return FRotator(); } };
struct FRotationMatrix { FRotator R; FRotationMatrix(const FRotator& In) : R(In) {}
	// Unreal's FRotationTranslationMatrix rows (X forward, Y right, Z up).
	FVector GetUnitAxis(EAxis::Type Axis) const
	{
		const double D = 3.14159265358979323846 / 180.0;
		const double SP = std::sin(R.Pitch * D), CP = std::cos(R.Pitch * D), SY = std::sin(R.Yaw * D), CY = std::cos(R.Yaw * D), SR = std::sin(R.Roll * D), CR = std::cos(R.Roll * D);
		switch (Axis)
		{
		case EAxis::X: return FVector(CP * CY, CP * SY, SP);
		case EAxis::Y: return FVector(SR * SP * CY - CR * SY, SR * SP * SY + CR * CY, -SR * CP);
		default:       return FVector(-(CR * SP * CY + SR * SY), CY * SR - CR * SP * SY, CR * CP);
		}
	}
	static FMatrix MakeFromZX(const FVector&, const FVector&) { return FMatrix(); } static FMatrix MakeFromXZ(const FVector&, const FVector&) { return FMatrix(); } static FMatrix MakeFromX(const FVector&) { return FMatrix(); } static FMatrix MakeFromZ(const FVector&) { return FMatrix(); } };

struct FIntPoint {
	int32 X = 0, Y = 0;
	FIntPoint() {} FIntPoint(int32 a, int32 b) : X(a), Y(b) {}
	FIntPoint operator+(const FIntPoint& O) const { return FIntPoint(X + O.X, Y + O.Y); }
	bool operator<(const FIntPoint& O) const { return X < O.X || (X == O.X && Y < O.Y); }
	bool operator==(const FIntPoint& O) const { return X == O.X && Y == O.Y; }
	static const FIntPoint ZeroValue;
};
inline const FIntPoint FIntPoint::ZeroValue(0, 0);

struct FLinearColor {
	float R = 0, G = 0, B = 0, A = 1;
	FLinearColor() {}
	FLinearColor(float r, float g, float b, float a = 1.f) : R(r), G(g), B(b), A(a) {}
	struct FColor QuantizeRound() const;
	bool Equals(const FLinearColor& O, float Tol = 1e-4f) const { return std::fabs(R - O.R) < Tol && std::fabs(G - O.G) < Tol && std::fabs(B - O.B) < Tol && std::fabs(A - O.A) < Tol; }
	template<class TColor, class = decltype(TColor::R)> explicit FLinearColor(const TColor& C) : R(C.R / 255.f), G(C.G / 255.f), B(C.B / 255.f), A(1.f) {}
	FLinearColor operator*(float S) const { return FLinearColor(R * S, G * S, B * S, A * S); }
	FLinearColor operator+(const FLinearColor& O) const { return FLinearColor(R + O.R, G + O.G, B + O.B, A + O.A); }
	FLinearColor operator-(const FLinearColor& O) const { return FLinearColor(R - O.R, G - O.G, B - O.B, A - O.A); }
	FLinearColor operator/(float S) const { return FLinearColor(R / S, G / S, B / S, A / S); }
	FLinearColor operator*(const FLinearColor& O) const { return FLinearColor(R * O.R, G * O.G, B * O.B, A * O.A); }
	FLinearColor& operator+=(const FLinearColor& O) { R += O.R; G += O.G; B += O.B; A += O.A; return *this; }
	float GetMax() const { return std::max(std::max(R, G), std::max(B, A)); }
	static const FLinearColor White, Black, Transparent, Gray;
};
inline const FLinearColor FLinearColor::White(1, 1, 1);
inline const FLinearColor FLinearColor::Black(0, 0, 0);
inline const FLinearColor FLinearColor::Transparent(0, 0, 0, 0);
inline const FLinearColor FLinearColor::Gray(0.5f, 0.5f, 0.5f);

struct FTransform { FRotator R; FVector T; FVector S = FVector(1, 1, 1); FTransform() {} FTransform(const FRotator& InR, const FVector& InT) : R(InR), T(InT) {} FTransform(const FRotator& InR, const FVector& InT, const FVector& InS) : R(InR), T(InT), S(InS) {} FVector InverseTransformVectorNoScale(const FVector& V) const { return V; } FVector TransformVector(const FVector& V) const { return V; } FVector InverseTransformPosition(const FVector& V) const { return V; } FVector TransformPosition(const FVector& V) const { return V; }
	FVector GetLocation() const { return T; } FVector GetScale3D() const { return S; } FRotator Rotator() const { return R; } };

struct FMath {
	template<class T> static T Min3(T A, T B, T C) { return std::min(A, std::min(B, C)); }
	template<class T> static T Max3(T A, T B, T C) { return std::max(A, std::max(B, C)); }
	template<class T> static T Clamp(const T X, const T Lo, const T Hi) { return X < Lo ? Lo : X > Hi ? Hi : X; }
	static float SmoothStep(float A, float B, float X) { if (X < A) return 0.f; if (X >= B) return 1.f; const float T = (X - A) / (B - A); return T * T * (3.f - 2.f * T); }
	template<class T> static T Max(const T A, const T B) { return A > B ? A : B; }
	template<class T> static T Min(const T A, const T B) { return A < B ? A : B; }
	template<class T> static T Abs(const T A) { return A < 0 ? -A : A; }
	template<class T, class U> static T Lerp(const T& A, const T& B, const U& Alpha) { return A + (B - A) * Alpha; }
	static std::mt19937& Gen() { static std::mt19937 G(12345); return G; }
	static float FRand() { return std::uniform_real_distribution<float>(0.f, 1.f)(Gen()); }
	static float FRandRange(float A, float B) { return A + (B - A) * FRand(); }
	static int32 RandRange(int32 A, int32 B) { return B <= A ? A : A + (int32)(Gen()() % (uint32)(B - A + 1)); }
	static bool RandBool() { return true; }
	static int32 Rand() { return (int32)(Gen()() & 0x7fffffff); }
	static float Sqrt(float V) { return std::sqrt(V); } static double Sqrt(double V) { return std::sqrt(V); }
	static float Pow(float A, float B) { return std::pow(A, B); }
	static float Sin(float V) { return std::sin(V); } static double Sin(double V) { return std::sin(V); }
	static float Cos(float V) { return std::cos(V); } static double Cos(double V) { return std::cos(V); }
	static float RoundToFloat(float V) { return std::round(V); }
	static float Exp(float V) { return std::exp(V); }
	static float Tan(float V) { return std::tan(V); } static double Tan(double V) { return std::tan(V); }
	static float Atan2(float Y, float X) { return std::atan2(Y, X); } static double Atan2(double Y, double X) { return std::atan2(Y, X); }
	static float Loge(float V) { return std::log(V); }
	static float Square(float V) { return V * V; }
	static float DegreesToRadians(float V) { return V * 3.14159265358979f / 180.f; } static double DegreesToRadians(double V) { return V * 3.14159265358979 / 180.0; }
	static bool IsNearlyZero(float V, float Tol = 1e-4f) { return std::fabs(V) < Tol; }
	static bool IsNearlyEqual(double A, double B, double Tol = 1e-8) { return std::fabs(A - B) <= Tol; }
	static FVector VRand() { return FVector(1, 0, 0); }
	static float FRandRange(double A, double B) { return (float)(A + (B - A) * FRand()); }
	static float FRandRange(float A, double B) { return (float)(A + (B - A) * FRand()); }
	static float FRandRange(double A, float B) { return (float)(A + (B - A) * FRand()); }
	static float GetMappedRangeValueClamped(const FVector2D&, const FVector2D&, float V) { return V; }
	static float Acos(float V) { return std::acos(V); }
	static float RadiansToDegrees(float V) { return V * 180.f / 3.14159265358979f; } static double RadiansToDegrees(double V) { return V * 180.0 / 3.14159265358979; }
	static int32 RoundToInt(float V) { return (int32)std::lround(V); }
	static int32 RoundToInt(double V) { return (int32)std::lround(V); }
	static int32 FloorToInt(float V) { return (int32)std::floor(V); }
	static float FloorToFloat(float V) { return std::floor(V); }
	static double FloorToDouble(double V) { return std::floor(V); }
	static float Fmod(float X, float Y) { return std::fmod(X, Y); }
	static int32 CeilToInt(float V) { return (int32)std::ceil(V); }
	static float CeilToFloat(float V) { return V; }
	static float Frac(float V) { return V - std::floor(V); }
	static float FInterpTo(float A, float B, float, float) { return B; }
	static float FInterpConstantTo(float A, float B, float, float) { return B; }
	static FRotator RInterpConstantTo(const FRotator& A, const FRotator& B, float, float) { return B; }
	static float FindDeltaAngleDegrees(float A, float B) { return B - A; }
};

struct FRandomStream {
	// Unreal's own generator (same constants and float trick), so seeds behave like the engine's.
	int32 InitialSeed = 0; mutable uint32 Seed = 0;
	FRandomStream() {}
	FRandomStream(int32 InSeed) : InitialSeed(InSeed), Seed((uint32)InSeed) {}
	void Initialize(int32 InSeed) { InitialSeed = InSeed; Seed = (uint32)InSeed; }
	void MutateSeed() const { Seed = (Seed * 196314165U) + 907633515U; }
	float GetFraction() const { MutateSeed(); uint32 Bits = 0x3F800000U | (Seed >> 9); float R; std::memcpy(&R, &Bits, 4); return R - 1.0f; }
	float FRand() const { return GetFraction(); }
	uint32 GetUnsignedInt() const { MutateSeed(); return Seed; }
	int32 RandHelper(int32 A) const { return A > 0 ? std::min((int32)(GetFraction() * (float)A), A - 1) : 0; }
	int32 RandRange(int32 Min, int32 Max) const { return Min + RandHelper((Max - Min) + 1); }
	float FRandRange(float A, float B) const { return A + (B - A) * FRand(); }
	FVector VRand() const;
};


// ---------------- UObject ----------------
class UClass {};
class UObject {
public:
	virtual ~UObject() {}
	class UWorld* GetWorld() const;
	template<class T> bool IsA() const { return dynamic_cast<const T*>(this) != nullptr; }
	void AddToRoot() {}
};
template<class T> class TSubclassOf { public: TSubclassOf() {} TSubclassOf(UClass*) {} };
template<class T> T* NewObject(UObject* Outer = nullptr) { return new T(); }
template<class T> T* NewObject(UObject* Outer, const TCHAR*) { return new T(); }
template<class T> void Swap(T& A, T& B) { std::swap(A, B); }
template<class T> T* LoadObject(UObject*, const TCHAR*) { return nullptr; }
template<class T, class U> T* Cast(U* P) { return dynamic_cast<T*>(P); }
template<class T, class U> const T* Cast(const U* P) { return dynamic_cast<const T*>(P); }

template<class T> class TObjectPtr {
public:
	T* P = nullptr;
	TObjectPtr() {}
	TObjectPtr(T* In) : P(In) {}
	TObjectPtr& operator=(T* In) { P = In; return *this; }
	T* operator->() const { return P; }
	operator T*() const { return P; }
	T* Get() const { return P; }
};
template<class T> class TWeakObjectPtr {
public:
	T* P = nullptr;
	TWeakObjectPtr() {}
	TWeakObjectPtr(T* In) : P(In) {}
	TWeakObjectPtr& operator=(T* In) { P = In; return *this; }
	T* Get() const { return MockIsDead(P) ? nullptr : P; }
	bool IsValid() const { return Get() != nullptr; }
	void Reset() { P = nullptr; }
	T* operator->() const { return Get(); }
	bool operator==(const TWeakObjectPtr& O) const { return P == O.P; }
};

namespace ConstructorHelpers {
	template<class T> struct FObjectFinder { T* Object = nullptr; FObjectFinder(const TCHAR*) {} bool Succeeded() const { return Object != nullptr; } };
}

// ---------------- enums ----------------
namespace ECollisionEnabled { enum Type { NoCollision, QueryOnly, PhysicsOnly, QueryAndPhysics }; }
enum ECollisionChannel { ECC_WorldStatic, ECC_WorldDynamic, ECC_Pawn, ECC_Visibility, ECC_Camera };
enum ECollisionResponse { ECR_Ignore, ECR_Overlap, ECR_Block };
namespace EComponentMobility { enum Type { Static, Stationary, Movable }; }
enum class ETeleportType { None, TeleportPhysics, ResetPhysics };
enum class EAutoPossessAI { Disabled, PlacedInWorld, Spawned, PlacedInWorldOrSpawned };
enum EMovementMode { MOVE_None, MOVE_Walking, MOVE_Falling };
enum class ESpawnActorCollisionHandlingMethod { Undefined, AlwaysSpawn, AdjustIfPossibleButAlwaysSpawn, AdjustIfPossibleButDontSpawnIfColliding, DontSpawnIfColliding };
enum class ELightUnits : uint8 { Unitless, Candelas, Lumens };
struct UCollisionProfile { static inline const FName BlockAll_ProfileName{}; };

struct FHitResult {};
struct FKey { std::string N; FKey() {} FKey(const FName& F) : N(F.N) {} FKey(const char* C) : N(C) {}
	bool IsValid() const { return !N.empty(); } FName GetFName() const { return FName(N.c_str()); } bool operator==(const FKey& O) const { return N == O.N; } bool operator!=(const FKey& O) const { return N != O.N; }
	bool IsTouch() const { return false; } bool IsAxis1D() const { return false; } bool IsAxis2D() const { return false; } bool IsAxis3D() const { return false; } bool IsGamepadKey() const { return false; } bool IsMouseButton() const { return false; }
	FText GetDisplayName(bool = true) const { return FText::FromString(FString(N.c_str())); } };   // as Unreal: "W", "Q"...
struct EKeys { static inline const FKey W{"W"}, C{"C"}, A{"A"}, S{"S"}, D{"D"}, Up{"Up"}, Down{"Down"}, Left{"Left"}, Right{"Right"}, SpaceBar{"SpaceBar"}, LeftAlt{"LeftAlt"}, LeftShift{"LeftShift"}, LeftControl{"LeftControl"},
	LeftMouseButton{"LMB"}, RightMouseButton{"RMB"}, MiddleMouseButton{"MMB"}, E{"E"}, F{"F"}, Q{"Q"}, I{"I"}, R{"R"}, X{"X"}, P{"P"}, M{"M"}, Tab{"Tab"}, BackSpace{"BackSpace"}, Enter{"Enter"}, Escape{"Escape"}, Delete{"Delete"},
	Gamepad_LeftX{"GLX"}, Gamepad_LeftY{"GLY"}, Gamepad_RightX{"GRX"}, Gamepad_RightY{"GRY"}, Gamepad_LeftThumbstick{"GL3"}, Gamepad_RightThumbstick{"GR3"},
	Gamepad_FaceButton_Bottom{"GA"}, Gamepad_FaceButton_Right{"GB"}, Gamepad_FaceButton_Left{"GX"}, Gamepad_FaceButton_Top{"GY"},
	Gamepad_LeftShoulder{"GLB"}, Gamepad_RightShoulder{"GRB"}, Gamepad_LeftTrigger{"GLT"}, Gamepad_RightTrigger{"GRT"}, Gamepad_Special_Left{"GSL"}, Gamepad_Special_Right{"GSR"},
	Gamepad_DPad_Up{"GDU"}, Gamepad_DPad_Down{"GDD"}, Gamepad_DPad_Left{"GDL"}, Gamepad_DPad_Right{"GDR"},
	Gamepad_LeftStick_Up{"GLSU"}, Gamepad_LeftStick_Down{"GLSD"}, Gamepad_LeftStick_Left{"GLSL"}, Gamepad_LeftStick_Right{"GLSR"};
	static void GetAllKeys(TArray<FKey>&) {} };

// ---------------- components ----------------
class AActor;
namespace EEndPlayReason { enum Type { Destroyed, LevelTransition, EndPlayInEditor, RemovedFromWorld, Quit }; }
class UActorComponent : public UObject { public: void RegisterComponent() {} void DestroyComponent(bool = false) {} void SetComponentTickEnabled(bool) {} };
class USceneComponent : public UActorComponent {
public:
	void SetupAttachment(USceneComponent*, FName = FName()) {}
	void SetRelativeLocation(const FVector& L) { MockLocation = L; } FVector MockLocation; FVector MockScale = FVector(1, 1, 1);
	void SetRelativeLocationAndRotation(const FVector&, const FRotator&) {}
	void SetRelativeRotation(const FRotator&) {}
	void SetRelativeScale3D(const FVector& S) { MockScale = S; }
	FVector GetRelativeLocation() const { return MockLocation; }
	FVector GetComponentLocation() const { return FVector(); }
	FVector GetForwardVector() const { return FVector(1, 0, 0); }   // an unturned component looks down +X
	void SetWorldLocation(const FVector&) {}
	void SetWorldRotation(const FRotator&) {}
	void SetMobility(EComponentMobility::Type) {}
	void SetVisibility(bool, bool = false) {}
	void SetHiddenInGame(bool B, bool = false) { bHiddenInGame = B; } bool bHiddenInGame = false;
	void AddLocalRotation(const FRotator&) {}
	void AddWorldRotation(const FRotator&) {}
	void SetUsingAbsoluteLocation(bool) {} void SetUsingAbsoluteScale(bool) {} USceneComponent* GetAttachParent() const { return nullptr; } void SetWorldScale3D(const FVector&) {} void SetWorldLocationAndRotation(const FVector&, const FRotator&) {}
	void SetUsingAbsoluteRotation(bool) {}
	FRotator GetRelativeRotation() const { return FRotator(); }
	FTransform GetComponentTransform() const;
	bool AttachToComponent(USceneComponent*, const struct FAttachmentTransformRules&, FName = FName()) { return true; }
};
struct FAttachmentTransformRules { static const FAttachmentTransformRules KeepRelativeTransform, KeepWorldTransform; };
inline const FAttachmentTransformRules FAttachmentTransformRules::KeepRelativeTransform{};
inline const FAttachmentTransformRules FAttachmentTransformRules::KeepWorldTransform{};
class UPrimitiveComponent;
struct FComponentBeginOverlapSignature {
	std::function<void(AActor*)> Bound;
	template<class U> void AddDynamicImpl(U* Obj, void (U::*Fn)(UPrimitiveComponent*, AActor*, UPrimitiveComponent*, int32, bool, const FHitResult&))
	{ Bound = [Obj, Fn](AActor* Other) { (Obj->*Fn)(nullptr, Other, nullptr, 0, false, FHitResult()); }; }
};
struct FOnProjectileStopDelegate {
	std::function<void()> Bound;
	template<class U> void AddDynamicImpl(U* Obj, void (U::*Fn)(const FHitResult&)) { Bound = [Obj, Fn]() { (Obj->*Fn)(FHitResult()); }; }
};
#define AddDynamic(Obj, Fn) AddDynamicImpl(Obj, Fn)
class UPrimitiveComponent : public USceneComponent {
public:
	bool CastShadow = true;
	FComponentBeginOverlapSignature OnComponentBeginOverlap;
	void SetCollisionEnabled(ECollisionEnabled::Type T) { CollisionType = T; } ECollisionEnabled::Type GetCollisionEnabled() const { return CollisionType; } ECollisionEnabled::Type CollisionType = ECollisionEnabled::QueryAndPhysics;
	void SetCollisionProfileName(FName) {}
	void SetCollisionObjectType(ECollisionChannel) {}
	void SetCollisionResponseToAllChannels(ECollisionResponse) {}
	void SetCollisionResponseToChannel(ECollisionChannel, ECollisionResponse) {}
	void SetGenerateOverlapEvents(bool) {}
	void SetCastShadow(bool) {}
};
class UMaterialInterface : public UObject {};
class UMaterialInstanceDynamic : public UMaterialInterface {
public:
	static UMaterialInstanceDynamic* Create(UMaterialInterface*, UObject*) { return nullptr; }
	void SetVectorParameterValue(FName, const FLinearColor&) {}
	void SetScalarParameterValue(FName, float) {}
	void SetTextureParameterValue(FName, class UTexture*) {}
};
class UMeshComponent : public UPrimitiveComponent { public: void SetMaterial(int32, UMaterialInterface*) {} UMaterialInterface* GetMaterial(int32) const { return nullptr; } };
class UStaticMesh : public UObject {};
struct FColor { uint8 R = 0, G = 0, B = 0, A = 255; FColor() {} FColor(uint8 r, uint8 g, uint8 b, uint8 a = 255) : R(r), G(g), B(b), A(a) {} static const FColor White;
	uint32 DWColor() const { return (uint32(A) << 24) | (uint32(R) << 16) | (uint32(G) << 8) | uint32(B); } };
inline FColor FLinearColor::QuantizeRound() const { auto Q = [](float V) { return (uint8)std::lround(std::clamp(V, 0.f, 1.f) * 255.f); }; return FColor(Q(R), Q(G), Q(B), Q(A)); }
inline const FColor FColor::White(255, 255, 255);
struct FProcMeshTangent {};
struct FProcMeshSection { TArray<uint32> ProcIndexBuffer; };
class UProceduralMeshComponent : public UMeshComponent { public: int32 GetNumSections() const { return 0; } FProcMeshSection* GetProcMeshSection(int32) { return nullptr; } bool IsVisible() const { return true; } bool bUseAsyncCooking = false;
	// Keeps section 0's triangles, so tests can measure what was built (the floor's holes).
	void CreateMeshSection(int32 S, const TArray<FVector>& V, const TArray<int32>& T, const TArray<FVector>&, const TArray<FVector2D>&, const TArray<FColor>&, const TArray<FProcMeshTangent>&, bool) { if (S == 0) { MockVerts = V; MockTris = T; } }
	TArray<FVector> MockVerts; TArray<int32> MockTris;
	void ClearAllMeshSections() {} };
class UStaticMeshComponent : public UMeshComponent { public: void SetStaticMesh(UStaticMesh*) {} UStaticMesh* GetStaticMesh() const { return nullptr; } };
class UInstancedStaticMeshComponent : public UStaticMeshComponent { public: void MarkRenderStateDirty() {} std::vector<FTransform> Instances; int32 AddInstance(const FTransform& T, bool = false) { Instances.push_back(T); return (int32)Instances.size() - 1; } int32 GetInstanceCount() const { return (int32)Instances.size(); } bool GetInstanceTransform(int32 i, FTransform& Out, bool = false) const { if (i < 0 || i >= (int32)Instances.size()) return false; Out = Instances[i]; return true; }
	bool UpdateInstanceTransform(int32 I, const FTransform& T, bool = false, bool = false, bool = false) { if (I < 0 || I >= (int32)Instances.size()) return false; Instances[I] = T; return true; } };
class UShapeComponent : public UPrimitiveComponent {};
class UBoxComponent : public UShapeComponent { public: void SetBoxExtent(const FVector&, bool = true) {} };
class USphereComponent : public UShapeComponent { public: float MockRadius = 0.f; void InitSphereRadius(float R) { MockRadius = R; } void SetSphereRadius(float R, bool = true) { MockRadius = R; } float GetScaledSphereRadius() const { return MockRadius; } };
class UCapsuleComponent : public UShapeComponent {
public:
	float MockRadius = 0.f, MockHalfHeight = 0.f;
	void InitCapsuleSize(float R, float H) { MockRadius = R; MockHalfHeight = H; }
	void SetCapsuleSize(float R, float H, bool = true) { MockRadius = R; MockHalfHeight = H; }
	float GetScaledCapsuleRadius() const { return MockRadius; }
	float GetScaledCapsuleHalfHeight() const { return MockHalfHeight; }
};
class UMovementComponent : public UActorComponent { public: USceneComponent* UpdatedComponent = nullptr; void StopMovementImmediately() {} };
class UCharacterMovementComponent : public UMovementComponent {
public:
	bool bOrientRotationToMovement = false, bUseControllerDesiredRotation = false;
	FRotator RotationRate;
	float MaxWalkSpeed = 0, MaxAcceleration = 0, BrakingDecelerationWalking = 0, GroundFriction = 0, JumpZVelocity = 0, AirControl = 0;
	bool IsFalling() const { return false; }
	EMovementMode MockMode = MOVE_Walking;
	void DisableMovement() { MockMode = MOVE_None; }
	void SetMovementMode(EMovementMode M) { MockMode = M; }
};
class UProjectileMovementComponent : public UMovementComponent {
public:
	float InitialSpeed = 0, MaxSpeed = 0, ProjectileGravityScale = 1;
	bool bRotationFollowsVelocity = false, bShouldBounce = false;
	FOnProjectileStopDelegate OnProjectileStop;
	FVector Velocity;   // set from InitialSpeed along the actor's facing when it begins play (live world)
};
class USpringArmComponent : public USceneComponent {
public:
	float TargetArmLength = 0; FVector SocketOffset; bool bUsePawnControlRotation = false, bEnableCameraLag = false, bDoCollisionTest = true;
	float CameraLagSpeed = 0, ProbeSize = 0;
	static inline const FName SocketName{};
};
class UCameraComponent : public USceneComponent { public: bool bUsePawnControlRotation = false; void SetFieldOfView(float) {} };
class ULightComponentBase : public USceneComponent { public: uint32 CastShadows : 1 = 0; void SetCastShadows(bool) {} };
class ULightComponent : public ULightComponentBase { public: void SetVolumetricScatteringIntensity(float) {} void SetIntensity(float V) { Intensity = V; } float Intensity = 0.f; void SetLightColor(const FLinearColor&, bool = true) {} };
class ULocalLightComponent : public ULightComponent { public: void SetIntensityUnits(ELightUnits) {} void SetAttenuationRadius(float) {} };
class UPointLightComponent : public ULocalLightComponent { public: float AttenuationRadius = 1000.f; void SetSourceRadius(float) {} };
class UDirectionalLightComponent : public ULightComponent { public: void SetAtmosphereSunLight(bool) {} };
class USkyLightComponent : public ULightComponentBase { public: bool bRealTimeCapture = false; void RecaptureSky() {} void SetIntensity(float) {} };

// ---------------- actors ----------------
struct FActorTickFunction { bool bStartWithTickEnabled = true; bool bCanEverTick = false; bool bTickEvenWhenPaused = false; };
struct FActorSpawnParameters { AActor* Owner = nullptr; ESpawnActorCollisionHandlingMethod SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::Undefined; };
struct FTimerHandle { uint64 Id = 0; bool IsValid() const { return Id != 0; } };
class FTimerManager {
public:
	// Kept always, fired only by MockTickWorld (so without a live world they never go off, as before).
	template<class U> void SetTimerForNextTick(U* Obj, void (U::*Fn)()) { FMockTimer T; T.At = MockWorld().Time; T.Fn = [Obj, Fn]() { (Obj->*Fn)(); }; MockWorld().Timers[MockWorld().NextTimer++] = T; }
	template<class U> void SetTimer(FTimerHandle& H, U* Obj, void (U::*Fn)(), float Rate, bool bLoop)
	{
		ClearTimer(H);
		if (Rate <= 0.f) return;
		FMockTimer T; T.At = MockWorld().Time + Rate; T.Rate = Rate; T.bLoop = bLoop; T.Fn = [Obj, Fn]() { (Obj->*Fn)(); };
		H.Id = MockWorld().NextTimer++;
		MockWorld().Timers[H.Id] = T;
	}
	void ClearTimer(FTimerHandle& H) { if (H.Id) MockWorld().Timers.erase(H.Id); H.Id = 0; }
	bool IsTimerActive(const FTimerHandle& H) const { return H.Id && MockWorld().Timers.count(H.Id) > 0; }
};
class AController;
class AActor : public UObject {
public:
	FActorTickFunction PrimaryActorTick;
	USceneComponent* RootComponent = nullptr;
	USceneComponent* GetRootComponent() const { return RootComponent; }
	float InitialLifeSpan = 0;
	virtual void Tick(float) {}
	virtual void BeginPlay() {}
	virtual void EndPlay(const EEndPlayReason::Type) {}
	void SetActorHiddenInGame(bool B) { bMockHidden = B; } bool bMockHidden = false; void SetActorLocationAndRotation(const FVector& L, const FRotator& R) { MockActorLocation = L; MockRotation = R; } bool IsHidden() const { return bMockHidden; }
	std::vector<UObject*> MockComponents;   // every default subobject, so the live world can find movement components
	template<class T> T* CreateDefaultSubobject(FName) { T* C = new T(); MockComponents.push_back(C); return C; }
	FVector MockActorLocation; FRotator MockRotation; FVector MockVelocity; AActor* MockOwner = nullptr; double MockDieAt = 0.0;
	FVector GetActorLocation() const { return MockActorLocation; }
	FRotator GetActorRotation() const { return MockRotation; }
	FVector GetActorForwardVector() const { return MockRotation.Vector(); }
	FVector GetVelocity() const { return MockVelocity; }
	FTransform GetActorTransform() const { return FTransform(MockRotation, MockActorLocation); }
	FVector GetActorRightVector() const { return FRotationMatrix(MockRotation).GetUnitAxis(EAxis::Y); }
	// A sweeping move stops where the live world's CanMove says it's blocked (walls, shut gates).
	bool MockSweepTo(const FVector& L) { if (MockWorld().bLive && MockWorld().CanMove && !MockWorld().CanMove(this, MockActorLocation, L)) return false; MockActorLocation = L; return true; }
	bool SetActorLocation(const FVector& L, bool bSweep = false, FHitResult* = nullptr, ETeleportType = ETeleportType::None) { if (bSweep) return MockSweepTo(L); MockActorLocation = L; return true; }
	void AddActorWorldOffset(const FVector& D, bool bSweep = false, FHitResult* = nullptr, ETeleportType = ETeleportType::None) { if (bSweep) MockSweepTo(MockActorLocation + D); else MockActorLocation += D; }
	bool SetActorRotation(const FRotator& R) { MockRotation = R; return true; }
	bool TeleportTo(const FVector& L, const FRotator& R, bool = false, bool = false) { MockActorLocation = L; MockRotation = R; return true; }
	bool bMockTickEnabled = true; void SetActorTickEnabled(bool b) { bMockTickEnabled = b; } bool IsActorTickEnabled() const { return bMockTickEnabled; }
	void FinishSpawning(const FTransform& T);
	bool Destroy();
	AActor* GetOwner() const { return MockOwner; }
	AController* GetInstigatorController() const { return nullptr; }
	FTimerManager& GetWorldTimerManager() const { static FTimerManager M; return M; }
};
class APawn : public AActor {
public:
	TSubclassOf<AController> AIControllerClass;
	EAutoPossessAI AutoPossessAI = EAutoPossessAI::Disabled;
	bool bUseControllerRotationPitch = false, bUseControllerRotationYaw = false, bUseControllerRotationRoll = false;
	FVector MockInput;   // gathered by AddMovementInput, used up by the live world's movement step
	AController* MockController = nullptr;
	void AddMovementInput(const FVector& D, float Scale = 1.f, bool = false) { MockInput += D * Scale; }
	AController* GetController() const { return MockController; }
};
class ACharacter : public APawn {
public:
	// Real (if inert) components, so a character can be built and driven in the tests.
	UCapsuleComponent* GetCapsuleComponent() const { return &MockCapsule; }
	UCharacterMovementComponent* GetCharacterMovement() const { return &MockMovement; }
	mutable UCapsuleComponent MockCapsule;
	mutable UCharacterMovementComponent MockMovement;
	void Jump() {}
	void LaunchCharacter(const FVector&, bool, bool) {}
};
class AController : public AActor { public: FRotator MockControlRotation; FRotator GetControlRotation() const { return MockControlRotation; } void SetControlRotation(const FRotator& R) { MockControlRotation = R; } };
struct FInputModeGameOnly {};
class APlayerController : public AController {
public:
	bool bShowMouseCursor = false;
	// Keys a test holds down, and keys pressed this frame (the test clears those after each tick).
	std::set<std::string> MockDown, MockPressed;
	bool IsInputKeyDown(const FKey& K) const { return MockDown.count(K.N) > 0; }
	bool WasInputKeyJustPressed(const FKey& K) const { return MockPressed.count(K.N) > 0; }
	bool GetInputMouseDelta(float&, float&) const { return false; }
	float GetInputAnalogKeyState(const FKey&) const { return 0.f; }
	void SetInputMode(const FInputModeGameOnly&) {}
};
class AAIController : public AController { public: static UClass* StaticClass() { return nullptr; } };
class AInfo : public AActor {};
class AGameModeBase : public AInfo {
public:
	TSubclassOf<APawn> DefaultPawnClass; TSubclassOf<APlayerController> PlayerControllerClass; TSubclassOf<class AHUD> HUDClass;
	virtual void StartPlay() {}
};
// Light actors own their component, as in Unreal (a spawned light is never without one).
class ALight : public AActor { public: ULightComponent* LightComponent = nullptr; ULightComponent* GetLightComponent() const { return LightComponent; } void SetMobility(EComponentMobility::Type) {} };
class ADirectionalLight : public ALight { public: ADirectionalLight() { LightComponent = CreateDefaultSubobject<UDirectionalLightComponent>(FName()); } static UClass* StaticClass() { return nullptr; } };
class ASkyLight : public AInfo { public: USkyLightComponent* LightComponent = CreateDefaultSubobject<USkyLightComponent>(FName()); static UClass* StaticClass() { return nullptr; } USkyLightComponent* GetLightComponent() const { return LightComponent; } };
class ASkyAtmosphere : public AInfo { public: static UClass* StaticClass() { return nullptr; } };
class UExponentialHeightFogComponent : public USceneComponent { public: void SetFogDensity(float) {} void SetFogHeightFalloff(float) {} void SetFogInscatteringColor(FLinearColor) {}
	void SetVolumetricFogScatteringDistribution(float) {} void SetVolumetricFogAlbedo(FColor) {} void SetVolumetricFogExtinctionScale(float) {} void SetVolumetricFog(bool) {} };
class AExponentialHeightFog : public AInfo { public: UExponentialHeightFogComponent* Component = CreateDefaultSubobject<UExponentialHeightFogComponent>(FName()); static UClass* StaticClass() { return nullptr; } UExponentialHeightFogComponent* GetComponent() const { return Component; } };
struct FVector4 { double X, Y, Z, W; FVector4(double a = 0, double b = 0, double c = 0, double d = 0) : X(a), Y(b), Z(c), W(d) {} };
struct FPostProcessSettings { bool bOverride_BloomIntensity = false, bOverride_BloomThreshold = false, bOverride_VignetteIntensity = false, bOverride_ColorContrast = false, bOverride_SceneFringeIntensity = false;
	float BloomIntensity = 0, BloomThreshold = 0, VignetteIntensity = 0, SceneFringeIntensity = 0; FVector4 ColorContrast;
	bool bOverride_AutoExposureBias = false, bOverride_ColorSaturation = false, bOverride_ColorGain = false; float AutoExposureBias = 0; FVector4 ColorSaturation, ColorGain; };
class APostProcessVolume : public AActor { public: static UClass* StaticClass() { return nullptr; } bool bUnbound = false; FPostProcessSettings Settings; };
enum EConsoleVariableFlags { ECVF_SetByGameSetting = 1 };
class IConsoleVariable { public: void Set(float, EConsoleVariableFlags) {} };
class IConsoleManager { public: static IConsoleManager& Get() { static IConsoleManager M; return M; } IConsoleVariable* FindConsoleVariable(const TCHAR*) { return nullptr; } };
class USaveGame : public UObject {};

class UFont : public UObject {};
class FTexture {}; inline FTexture* GWhiteTexture = nullptr;
enum ESimpleElementBlendMode { SE_BLEND_Opaque, SE_BLEND_Translucent };
struct FCanvasItem { ESimpleElementBlendMode BlendMode = SE_BLEND_Opaque; void SetColor(const FLinearColor&) {} };
struct FCanvasTriangleItem : FCanvasItem { FCanvasTriangleItem(const FVector2D&, const FVector2D&, const FVector2D&, const FTexture*) {} };
class UCanvas : public UObject { public: float ClipX = 0, ClipY = 0; void DrawItem(FCanvasItem&) {} };
class UGameUserSettings { public: void SetOverallScalabilityLevel(int32) {} void SetFrameRateLimit(float) {} void SetVSyncEnabled(bool) {}
	void SetResolutionScaleValueEx(float) {} void SetDynamicResolutionEnabled(bool) {} void ApplySettings(bool) {}
	void RunHardwareBenchmark(int32 = 10, float = 1.f, float = 1.f) {} float GetLastCPUBenchmarkResult() const { return -1.f; } float GetLastGPUBenchmarkResult() const { return -1.f; } };
class UEngine { public: UGameUserSettings* GetGameUserSettings() { return nullptr; } UFont* GetSmallFont() { return nullptr; } UFont* GetMediumFont() { return nullptr; } UFont* GetLargeFont() { return nullptr; } };
inline UEngine* GEngine = nullptr;

enum EPixelFormat { PF_Unknown, PF_B8G8R8A8 };
enum TextureFilter { TF_Nearest, TF_Bilinear, TF_Trilinear };
enum ELockMode { LOCK_READ_ONLY, LOCK_READ_WRITE };
enum EBlendMode { BLEND_Opaque, BLEND_Masked, BLEND_Translucent };
struct FByteBulkData { std::vector<uint8> Bytes; void* Lock(int) { return Bytes.data(); } void* Realloc(int64 N) { Bytes.resize(size_t(N)); return Bytes.data(); } void Unlock() {} };
struct FTexture2DMipMap { FByteBulkData BulkData; int32 SizeX = 0, SizeY = 0; FTexture2DMipMap() {} FTexture2DMipMap(int32 X, int32 Y, int32 = 1) : SizeX(X), SizeY(Y) {} };
template<class T> class TIndirectArray {
public:
	std::vector<std::unique_ptr<T>> V;
	int32 Add(T* P) { V.emplace_back(P); return int32(V.size()) - 1; }
	void AddDefaulted() { V.emplace_back(new T()); }
	int32 Num() const { return int32(V.size()); }
	T& operator[](int32 i) { return *V[i]; }
	const T& operator[](int32 i) const { return *V[i]; }
};
struct FTexturePlatformData { TIndirectArray<FTexture2DMipMap> Mips; };
enum TextureAddress { TA_Wrap, TA_Clamp, TA_Mirror };
enum TextureCompressionSettings { TC_Default, TC_Normalmap, TC_VectorDisplacementmap };
class UTexture : public UObject { public: bool SRGB = true; TextureFilter Filter = TF_Bilinear; TextureCompressionSettings CompressionSettings = TC_Default; void UpdateResource() {} };
class UTexture2D : public UTexture {
public:
	FTexturePlatformData Data;
	FTexturePlatformData* GetPlatformData() { return &Data; }
	TextureAddress AddressX = TA_Wrap, AddressY = TA_Wrap;
	static UTexture2D* CreateTransient(int32 W, int32 H, EPixelFormat = PF_B8G8R8A8) { UTexture2D* T = new UTexture2D(); T->Data.Mips.AddDefaulted(); T->Data.Mips[0].BulkData.Bytes.resize(size_t(W) * H * 4); return T; }
};
class AHUD : public AActor {
public:
	UCanvas* Canvas = nullptr;
	virtual void DrawHUD() {}
	void DrawRect(FLinearColor, float, float, float, float) {}
	void DrawTexture(UTexture*, float, float, float, float, float, float, float, float, FLinearColor = FLinearColor::White, EBlendMode = BLEND_Translucent, float = 1.f, bool = false, float = 0.f, FVector2D = FVector2D()) {}
	void DrawText(const FString&, FLinearColor, float, float, UFont* = nullptr, float = 1.f, bool = false) {}
	void GetTextSize(const FString&, float&, float&, UFont* = nullptr, float = 1.f) const {}
	FVector Project(FVector, bool = true) const { return FVector(); }
	APawn* GetOwningPawn() const { return nullptr; }
};

class AGameModeBase;
class UWorld : public UObject {
public:
	// Live world: built, placed, registered and begun, as Unreal's SpawnActor does. Otherwise nothing.
	template<class T> T* SpawnActor(UClass*, const FVector& L, const FRotator& R, const FActorSpawnParameters& P = FActorSpawnParameters())
	{
		if (!MockWorld().bLive) return nullptr;
		T* A = new T();
		A->MockActorLocation = L; A->MockRotation = R; A->MockOwner = P.Owner;
		MockRegister(A);
		MockBeginPlay(A);
		return A;
	}
	template<class T> T* SpawnActorDeferred(UClass*, const FTransform& X, AActor* Owner = nullptr, APawn* = nullptr, ESpawnActorCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::Undefined)
	{
		if (!MockWorld().bLive) return nullptr;
		T* A = new T();
		A->MockActorLocation = X.T; A->MockRotation = X.R; A->MockOwner = Owner;
		MockRegister(A);   // begins play in FinishSpawning
		return A;
	}
	static void MockRegister(AActor* A);
	static void MockBeginPlay(AActor* A);
	float GetTimeSeconds() const { return (float)MockWorld().Time; }
	float GetRealTimeSeconds() const { return (float)MockWorld().Time; }
	float GetDeltaSeconds() const { return MockWorld().Dt; }
	bool IsPaused() const { return false; }
	template<class T> T* GetAuthGameMode() const { return dynamic_cast<T*>(MockGameMode); }
	static inline AGameModeBase* MockGameMode = nullptr;   // tests that need one set it
};
inline UWorld* UObject::GetWorld() const { static UWorld World; return &World; }
// The live world's actors of type T (a snapshot taken when the iterator is made, as safe as Unreal's for
// destroying while iterating). Without a live world there are none.
template<class T> class TActorIterator {
public:
	std::vector<T*> List; size_t I = 0;
	TActorIterator(UWorld*) { for (AActor* A : MockWorld().Actors) if (T* C = dynamic_cast<T*>(A)) List.push_back(C); Skip(); }
	void Skip() { while (I < List.size() && MockIsDead(List[I])) ++I; }
	explicit operator bool() const { return I < List.size(); }
	TActorIterator& operator++() { ++I; Skip(); return *this; }
	T* operator*() const { return List[I]; }
	T* operator->() const { return List[I]; }
};
class USoundBase : public UObject { public: float Duration = 0.f; };
#define INDEFINITELY_LOOPING_DURATION 10000.f
enum ESoundGroup { SOUNDGROUP_Default };
class USoundWave : public USoundBase { public: int32 NumChannels = 1; bool bLooping = false; ESoundGroup SoundGroup = SOUNDGROUP_Default; void SetSampleRate(uint32) {} };
class USoundWaveProcedural : public USoundWave { public: void QueueAudio(const uint8*, int32) {} void ResetAudio() {} int32 GetAvailableAudioByteCount() const { return 0; } };
enum class EAttenuationShape : uint8 { Sphere, Capsule, Box, Cone };
enum class EReverbSendMethod : uint8 { Linear, CustomCurve, Manual };
struct FSoundAttenuationSettings { bool bAttenuate = true; bool bSpatialize = true; EAttenuationShape AttenuationShape = EAttenuationShape::Sphere; FVector AttenuationShapeExtents; float FalloffDistance = 0.f;
	bool bEnableReverbSend = false; EReverbSendMethod ReverbSendMethod = EReverbSendMethod::Linear; float ReverbWetLevelMin = 0.f, ReverbWetLevelMax = 0.f, ReverbDistanceMin = 0.f, ReverbDistanceMax = 0.f;
	bool bAttenuateWithLPF = false; float LPFRadiusMin = 3000.f, LPFRadiusMax = 6000.f, LPFFrequencyAtMin = 20000.f, LPFFrequencyAtMax = 20000.f; };
class UReverbEffect : public UObject { public: float Density = 1, Diffusion = 1, Gain = 0.32f, GainHF = 0.89f, DecayTime = 1.49f, DecayHFRatio = 0.83f, ReflectionsGain = 0.05f, ReflectionsDelay = 0.007f, LateGain = 1.26f, LateDelay = 0.011f, AirAbsorptionGainHF = 0.994f, RoomRolloffFactor = 0; };
class USoundAttenuation : public UObject { public: FSoundAttenuationSettings Attenuation; };
class USoundConcurrency : public UObject {};
class UAudioComponent : public USceneComponent { public: bool bIsUISound = false; uint8 bAllowSpatialization : 1 = 0; class USoundAttenuation* AttenuationSettings = nullptr; void Play(float = 0.f) {} void Stop() {} void SetVolumeMultiplier(float) {} void SetSound(USoundBase*) {} };
struct FPlatformTime { static double Seconds() { return MockWorld().Time; } };
struct FMemory { static void* Memcpy(void* D, const void* S, size_t N) { return S && D ? std::memcpy(D, S, N) : D; } };
namespace EQuitPreference { enum Type { Quit, Background }; }
class UKismetSystemLibrary { public: static void QuitGame(const UObject*, APlayerController*, EQuitPreference::Type, bool) {} };
class UGameplayStatics {
public:
	static void ActivateReverbEffect(const UObject*, UReverbEffect*, FName, float = 0.f, float = 0.5f, float = 2.f) {}
	static void DeactivateReverbEffect(const UObject*, FName) {}
public:
	static void SetGlobalTimeDilation(const UObject*, float) {}
	static float GetGlobalTimeDilation(const UObject*) { return 1.f; }
public:
	static UAudioComponent* SpawnSoundAtLocation(const UObject*, USoundBase*, FVector, FRotator = FRotator(), float = 1.f, float = 1.f, float = 0.f, USoundAttenuation* = nullptr, USoundConcurrency* = nullptr, bool = true) { return nullptr; }
	static UAudioComponent* CreateSound2D(const UObject*, USoundBase*, float = 1.f, float = 1.f, float = 0.f, USoundConcurrency* = nullptr, bool = false, bool = true) { return nullptr; }
	static bool IsGamePaused(const UObject*) { return false; }
	static bool SetGamePaused(const UObject*, bool) { return true; }
	static APawn* GetPlayerPawn(const UObject*, int32) { return MockPlayerPawn; }
	// Save slots: none until a test opts in by setting MockNewSave (StaticClass() is null in the mock, so the
	// test says what CreateSaveGameObject makes). Saved objects are kept as they are, like a disk that never fails.
	static bool DoesSaveGameExist(const FString& Slot, int32) { return MockSlots().count(Slot.S) > 0; }
	static USaveGame* LoadGameFromSlot(const FString& Slot, int32) { auto It = MockSlots().find(Slot.S); return It == MockSlots().end() ? nullptr : It->second; }
	static USaveGame* CreateSaveGameObject(UClass*) { return MockNewSave ? MockNewSave() : nullptr; }
	static bool SaveGameToSlot(USaveGame* Save, const FString& Slot, int32) { if (MockNewSave && Save) MockSlots()[Slot.S] = Save; return true; }
	static void AsyncSaveGameToSlot(USaveGame* Save, const FString& Slot, int32 User) { SaveGameToSlot(Save, Slot, User); }
	static inline APawn* MockPlayerPawn = nullptr;
	static inline std::function<USaveGame*()> MockNewSave;
	static std::map<std::string, USaveGame*>& MockSlots() { static std::map<std::string, USaveGame*> Slots; return Slots; }
};
// AActor::FinishSpawning lives on AActor in UE

inline FTransform USceneComponent::GetComponentTransform() const { return FTransform(); }

template<class T> struct TObjectIterator { T* P = nullptr; explicit operator bool() const { return P != nullptr; } T* operator->() const { return P; } T* operator*() const { return P; } void operator++() {} };

inline FVector FRandomStream::VRand() const { FVector V; do { V = FVector(FRandRange(-1, 1), FRandRange(-1, 1), FRandRange(-1, 1)); } while (V.SizeSquared() > 1.0 || V.SizeSquared() < 1e-4); return V.GetSafeNormal(); }

inline void DrawDebugLine(const UWorld*, const FVector&, const FVector&, const FColor&, bool = false, float = -1.f, uint8 = 0, float = 0.f) {}
inline void DrawDebugPoint(const UWorld*, const FVector&, float, const FColor&, bool = false, float = -1.f, uint8 = 0) {}
inline void DrawDebugString(const UWorld*, const FVector&, const FString&, AActor* = nullptr, const FColor& = FColor(255, 255, 255), float = -1.f, bool = false, float = 1.f) {}
inline void DrawDebugCircle(const UWorld*, const FVector&, float, int32, const FColor&, bool = false, float = -1.f, uint8 = 0, float = 0.f, FVector = FVector(0, 1, 0), FVector = FVector(1, 0, 0), bool = true) {}

inline int32 FString::ParseIntoArray(TArray<FString>& Out, const TCHAR* Delim, bool bCullEmpty) const
{
	Out.Reset();
	const std::string D = FString(Delim).S;
	size_t Start = 0;
	while (true)
	{
		const size_t At = D.empty() ? std::string::npos : S.find(D, Start);
		const std::string Piece = S.substr(Start, At == std::string::npos ? std::string::npos : At - Start);
		if (!bCullEmpty || !Piece.empty()) { FString F; F.S = Piece; Out.Add(F); }
		if (At == std::string::npos) break;
		Start = At + D.size();
	}
	return Out.Num();
}

// ---- Async (Async/Async.h) --------------------------------------------------------------------------
enum class EAsyncExecution { TaskGraph, TaskGraphMainThread, Thread, ThreadIfForkSafe, ThreadPool, LargeThreadPool };
template<class T> class TFuture {
public:
	std::shared_future<T> F;
	TFuture() = default;
	explicit TFuture(std::shared_future<T> In) : F(std::move(In)) {}
	bool IsValid() const { return F.valid(); }
	bool IsReady() const { return F.valid() && F.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
	const T& Get() const { return F.get(); }
};
template<class Fn> auto Async(EAsyncExecution, Fn&& Function) -> TFuture<decltype(Function())>
{
	return TFuture<decltype(Function())>(std::async(std::launch::async, std::forward<Fn>(Function)).share());
}
inline UObject* GetTransientPackage() { static UObject Package; return &Package; }
struct FCString { static int32 Strcmp(const TCHAR* A, const TCHAR* B) { while (*A && *A == *B) { ++A; ++B; } return int32(*A) - int32(*B); } };
inline uint64 GFrameCounter = 0;
struct FDateTime {
	int64 Ticks = 0;
	FDateTime() {}
	explicit FDateTime(int64 T) : Ticks(T) {}
	static FDateTime UtcNow() { return FDateTime((int64)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count() * 10 + 621355968000000000LL); }
	int64 GetTicks() const { return Ticks; }
	FString ToString(const TCHAR*) const { return FString(TEXT("2026-01-01 00:00 UTC")); }
};

// ---------------- the live world: lifecycle and the frame step ----------------
inline void UWorld::MockRegister(AActor* A)
{
	A->bMockTickEnabled = A->bMockTickEnabled && A->PrimaryActorTick.bStartWithTickEnabled;
	MockWorld().Actors.push_back(A);
}
inline void UWorld::MockBeginPlay(AActor* A)
{
	A->BeginPlay();
	if (A->InitialLifeSpan > 0.f) A->MockDieAt = MockWorld().Time + A->InitialLifeSpan;
	// A projectile sets off along its spawn facing (UProjectileMovementComponent::InitializeComponent).
	for (UObject* C : A->MockComponents)
		if (UProjectileMovementComponent* P = dynamic_cast<UProjectileMovementComponent*>(C))
			P->Velocity = A->GetActorForwardVector() * P->InitialSpeed;
}
inline void AActor::FinishSpawning(const FTransform&) { if (MockWorld().bLive) UWorld::MockBeginPlay(this); }
inline bool AActor::Destroy()
{
	FMockWorldState& W = MockWorld();
	if (!W.bLive || MockIsDead(this)) return true;
	W.Dead.insert(this);
	W.Actors.erase(std::remove(W.Actors.begin(), W.Actors.end(), this), W.Actors.end());
	EndPlay(EEndPlayReason::Destroyed);
	return true;
}

// Registers an actor a test made itself (the player, the game mode) and, by default, begins its play.
inline void MockAddToWorld(AActor* A, bool bBeginPlay = true) { UWorld::MockRegister(A); if (bBeginPlay) UWorld::MockBeginPlay(A); }

// One frame of the live world: timers, then each actor's tick followed by its movement (characters walk
// at MaxWalkSpeed where their input points, turning as their movement settings say; projectiles fly and
// stop at whatever CanMove refuses), lifespans, then overlaps between projectiles' spheres and characters'
// capsules. Simplified on purpose: no gravity or jumping (moves follow the floor's height, if the test gives
// GroundZ, else they're flat), turning and acceleration are instant, and bodies don't push each other.
inline void MockTickWorld(float Dt)
{
	FMockWorldState& W = MockWorld();
	W.Dt = Dt;
	W.Time += Dt;
	++GFrameCounter;

	std::vector<uint64_t> Due;
	for (auto& KV : W.Timers) if (KV.second.At <= W.Time) Due.push_back(KV.first);
	for (uint64_t Id : Due)
	{
		auto It = W.Timers.find(Id);
		if (It == W.Timers.end()) continue;   // cleared by an earlier one
		std::function<void()> Fn = It->second.Fn;
		if (It->second.bLoop) It->second.At += It->second.Rate; else W.Timers.erase(It);
		Fn();
	}

	const std::vector<AActor*> Snapshot = W.Actors;
	for (AActor* A : Snapshot)
	{
		if (MockIsDead(A)) continue;
		if (A->PrimaryActorTick.bCanEverTick && A->bMockTickEnabled) A->Tick(Dt);
		if (MockIsDead(A)) continue;
		if (ACharacter* C = dynamic_cast<ACharacter*>(A))
		{
			FVector In(C->MockInput.X, C->MockInput.Y, 0.0);
			C->MockInput = FVector();
			UCharacterMovementComponent* M = C->GetCharacterMovement();
			if (M->MockMode == MOVE_None) { C->MockVelocity = FVector(); continue; }
			if (In.Size() > 1.0) In = In.GetSafeNormal();
			const FVector Vel = In * M->MaxWalkSpeed;
			const AController* Ctrl = C->GetController();
			if (M->bUseControllerDesiredRotation && Ctrl) C->MockRotation = FRotator(0.0, Ctrl->GetControlRotation().Yaw, 0.0);
			else if (M->bOrientRotationToMovement && Vel.Size() > 1.0) C->MockRotation = FRotator(0.0, std::atan2(Vel.Y, Vel.X) * 180.0 / 3.14159265358979323846, 0.0);
			else if (C->bUseControllerRotationYaw && Ctrl) C->MockRotation = FRotator(0.0, Ctrl->GetControlRotation().Yaw, 0.0);
			const FVector From = C->MockActorLocation;
			if (Vel.Size() > 0.0) C->MockSweepTo(From + Vel * Dt);
			if (W.GroundZ) C->MockActorLocation.Z = W.GroundZ(C->MockActorLocation) + C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			C->MockVelocity = (C->MockActorLocation - From) / Dt;
		}
		for (UObject* Comp : A->MockComponents)
		{
			UProjectileMovementComponent* P = dynamic_cast<UProjectileMovementComponent*>(Comp);
			if (!P || P->Velocity.IsNearlyZero()) continue;
			A->MockVelocity = P->Velocity;
			if (!A->MockSweepTo(A->MockActorLocation + P->Velocity * Dt))
			{
				P->Velocity = FVector();
				if (P->OnProjectileStop.Bound) P->OnProjectileStop.Bound();
			}
		}
	}

	for (AActor* A : std::vector<AActor*>(W.Actors))
		if (A->MockDieAt > 0.0 && W.Time >= A->MockDieAt) A->Destroy();

	// Overlaps: a sphere that reports them against every character's capsule (flat distance, loose height).
	std::vector<ACharacter*> Bodies;
	for (AActor* A : W.Actors) if (ACharacter* C = dynamic_cast<ACharacter*>(A)) Bodies.push_back(C);
	for (AActor* A : std::vector<AActor*>(W.Actors))
	{
		USphereComponent* S = dynamic_cast<USphereComponent*>(A->RootComponent);
		if (!S || !S->OnComponentBeginOverlap.Bound || S->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
		for (ACharacter* C : Bodies)
		{
			if (MockIsDead(A)) break;
			if (C == A || MockIsDead(C)) continue;
			const std::pair<const void*, const void*> Key(A, C);
			const bool bTouch = FVector::Dist2D(A->MockActorLocation, C->MockActorLocation) <= S->MockRadius + C->GetCapsuleComponent()->MockRadius
				&& std::fabs(A->MockActorLocation.Z - C->MockActorLocation.Z) <= C->GetCapsuleComponent()->MockHalfHeight + S->MockRadius + 100.0;
			if (bTouch && !W.Overlapping.count(Key)) { W.Overlapping.insert(Key); S->OnComponentBeginOverlap.Bound(C); }
			else if (!bTouch) W.Overlapping.erase(Key);
		}
	}
}

// Ends the live world: destroys every actor (EndPlay runs), forgets timers and resets the clock.
inline void MockEndWorld()
{
	FMockWorldState& W = MockWorld();
	for (AActor* A : std::vector<AActor*>(W.Actors)) A->Destroy();
	W = FMockWorldState();
	GFrameCounter = 0;
}
