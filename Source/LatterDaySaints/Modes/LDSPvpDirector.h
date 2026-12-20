#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDSPvpDirector.generated.h"

class ALDSPlayerState;
class SWidget;

UENUM(BlueprintType)
enum class ELDSPvpKind : uint8
{
	None,
	Duel,      // first to Goal kills, with the default kit
	GunGame,   // an 11-weapon ladder: every kill earns the next gun, the last is the knife
};

UENUM(BlueprintType)
enum class ELDSPvpPhase : uint8
{
	Waiting,   // fewer than two players
	Live,
	Over,      // someone has won; a new match starts shortly
};

/**
 * The browser's two player-versus-player games (main.js setGameMode, roundCheck, takeDamage 8886, netMsg 'k' 9002, LADDER 4136):
 *  - Duel: free for all with the default kit; a kill is +150 points; first to Goal kills (default 5) wins.
 *  - Gun game: everyone starts on the carbine; each kill earns the next of carbine, smg, pump, battle, revolver, lmg, plasma, bolt,
 *    rocket, pistol, claw; the knife kill (the 11th) wins. Dying never costs a rung. No buying, no weapon swapping.
 * A fallen player is back in three seconds at a random place 9-17 m from the field's centre, at full health and ammo. The winner is
 * announced, and a new match begins after six seconds. Two players are needed; with one the game waits ("Waiting for another player").
 *
 * Server authoritative (a listen server: `open L_Valley?listen?mode=duel`, the menu, or `LDSHost L_Valley duel`). Phase, goal and the
 * scores (ALDSPlayerState::PvpKills/PvpRank/PvpDeaths) replicate; every machine draws a small score plate from them. While it is live (and
 * only then) players can hurt each other (ULDSCombatLibrary::ApplyDamage asks PlayersCanHurt); in co-op there is no friendly fire.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSPvpDirector : public AActor
{
	GENERATED_BODY()

public:
	ALDSPvpDirector();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static ELDSPvpKind ParseOption(const FString& Mode);
	/** The URL options for hosting: "listen?mode=duel". */
	static FString HostOptions(ELDSPvpKind K);
	/** The 11 weapons, in order. */
	static const TArray<FName>& Ladder();
	/** The running PvP director, or null. */
	static ALDSPvpDirector* Get(const UWorld* World);
	/** True while a PvP match is live: the only time one player's shot can hurt another. */
	static bool PlayersCanHurt(const UWorld* World);
	/** True in any PvP game (waiting, live or over): buying and the forge are shut. */
	static bool IsPvp(const UWorld* World);

	/** Server. Sets the game; the match starts by itself once two players are in. */
	void Configure(ELDSPvpKind K, int32 NewGoal);
	/** Server, testing: end the match now with this player (PlayerName prefix) as the winner. */
	void ForceWin(const FString& PlayerName);

	UFUNCTION(BlueprintPure, Category = "PvP") ELDSPvpKind GetKind() const { return Kind; }
	UFUNCTION(BlueprintPure, Category = "PvP") ELDSPvpPhase GetPhase() const { return Phase; }
	UFUNCTION(BlueprintPure, Category = "PvP") int32 GetGoal() const { return Goal; }
	FString Describe() const;

	UPROPERTY(EditAnywhere, Category = "PvP") float RespawnDelay = 3.f;
	UPROPERTY(EditAnywhere, Category = "PvP") float NextMatchDelay = 6.f;
	UPROPERTY(EditAnywhere, Category = "PvP") int32 KillPoints = 150;
	// The field's centre (the browser's (4, 2) m) and the ring a respawn picks from (9-17 m), cm.
	UPROPERTY(EditAnywhere, Category = "PvP") FVector FieldCentre = FVector(400.f, 200.f, 0.f);
	UPROPERTY(EditAnywhere, Category = "PvP") float RingMin = 900.f;
	UPROPERTY(EditAnywhere, Category = "PvP") float RingMax = 1700.f;

private:
	void ServerTick(float Now);
	void StartMatch();
	void Win(ALDSPlayerState* Winner);
	void HandleDeath(AActor* Victim, AActor* Killer, float Damage);
	void Respawn(ALDSPlayerState* PS);
	void GiveKit(ALDSPlayerState* PS);
	void Notify(ALDSPlayerState* PS, const FString& Title, const FString& Sub, float Secs);
	void NotifyAll(const FString& Title, const FString& Sub, float Secs);
	bool PickSpawn(const APlayerController* Who, FVector& OutAt) const;
	void BindPlayers();
	void ShowPlate();
	void HidePlate();
	FText PlateText() const;
	FString KitLine(const ALDSPlayerState* PS) const;

	UFUNCTION() void OnRep_Phase();

	UPROPERTY(Replicated) ELDSPvpKind Kind = ELDSPvpKind::None;
	UPROPERTY(ReplicatedUsing = OnRep_Phase) ELDSPvpPhase Phase = ELDSPvpPhase::Waiting;
	UPROPERTY(Replicated) int32 Goal = 5;
	UPROPERTY(Replicated) FString Winner;

	TMap<TWeakObjectPtr<ALDSPlayerState>, double> RespawnAt;   // server: who is down, and when they rise
	TSet<TWeakObjectPtr<ALDSPlayerState>> Bound;
	double OverAt = 0.0;
	double NextCheck = 0.0;
	TSharedPtr<SWidget> Plate;
};
