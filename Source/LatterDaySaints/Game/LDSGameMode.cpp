#include "Game/LDSGameMode.h"

#include "Player/LDSCharacter.h"

ALDSGameMode::ALDSGameMode()
{
	DefaultPawnClass = ALDSCharacter::StaticClass();
}
