#pragma once

#include "CoreMinimal.h"

/**
 * Procedural finger poses for the first-person hands, applied over the clips (LDSViewModelAnimInstance).
 * One pose per grip family and hand, read from Data/grip_poses.txt (re-read whenever the file changes, so it can be
 * tuned while playing). All angles are degrees; positive curls toward the palm.
 *
 *   <family> <L|R> weight <0..1>
 *   <family> <L|R> index|middle|ring|pinky <knuckle> <middle joint> <tip> <spread>
 *   <family> <L|R> thumb <oppose> <abduct> <twist> <curl>
 *   <family> support <x> <y> <z> <pitch> <yaw> <roll> [weight]   (left-hand IK target on the fore-end)
 */
struct FLDSFingerPose
{
	float Knuckle = 0.f;
	float Middle = 0.f;
	float Tip = 0.f;
	float Spread = 0.f;   // + moves the finger away from its neighbours' centre line, in the palm plane
};

struct FLDSThumbPose
{
	float Oppose = 0.f;   // thumb_01 flexed across the palm
	float Abduct = 0.f;   // thumb_01 swung in the palm plane (+ away from the index finger)
	float Twist = 0.f;    // thumb_01 rolled about its own length
	float Curl = 0.f;     // thumb_02 and thumb_03 flexion (thumb_03 takes 80%)
};

struct FLDSHandGrip
{
	bool bActive = false;
	float Weight = 1.f;
	FLDSFingerPose Fingers[4];   // index, middle, ring, pinky
	FLDSThumbPose Thumb;
};

/** Support-hand IK target on the fore-end, in the gun's frame (X along the barrel, Y right, Z up). */
struct FLDSSupportPose
{
	bool bActive = false;
	FVector Pos = FVector::ZeroVector;   // added to the clip hand's position along the barrel (X); Y and Z are measured from the bore line
	FVector Rot = FVector::ZeroVector;   // pitch, yaw, roll of the hand (degrees), starting from fingers right, palm up
	float Weight = 1.f;
};

struct FLDSFamilyGrip
{
	FLDSSupportPose Support;
	FLDSHandGrip Hand[2];   // 0 = left, 1 = right
};

struct FLDSGripTable
{
	TMap<FName, FLDSFamilyGrip> Families;
	const FLDSHandGrip* Find(FName Family, bool bRight) const
	{
		const FLDSFamilyGrip* F = Families.Find(Family);
		return F && F->Hand[bRight ? 1 : 0].bActive ? &F->Hand[bRight ? 1 : 0] : nullptr;
	}

	/** Parse Data/grip_poses.txt (project dir). Returns an empty table if the file is missing. */
	static TSharedRef<FLDSGripTable> Load(FDateTime& OutTimestamp);
	static FString FilePath();
};
