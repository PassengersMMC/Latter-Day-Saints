#include "Game/LDSGameMode.h"

#include "Game/LDSPlayerState.h"
#include "Player/LDSCharacter.h"

ALDSGameMode::ALDSGameMode()
{
	DefaultPawnClass = ALDSCharacter::StaticClass();
	PlayerStateClass = ALDSPlayerState::StaticClass();
}
