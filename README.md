# Quest ECS Plugin for Unreal Engine

**Quest ECS Plugin** is a high-performance, Data-Oriented Entity Component System (ECS) framework for managing quests and objectives in Unreal Engine 5.5+. It abandons the traditional, heavy object-oriented approach in favor of memory-friendly arrays, making it ideal for games with thousands of concurrent active quests.

## Core Architecture
- **Data-Oriented Design (DOD):** Implements a Hot/Cold Data Split (Structure of Arrays - SoA). Frequently iterated data (like progress and status) is kept in tightly packed "hot" arrays for maximum CPU cache locality. Rarely accessed data (like debug names or UI texts) is kept in "cold" arrays.
- **Event-Driven Indexing:** Features an `EventObjectiveIndex` that maps Gameplay Tags directly to objective indices. This means event dispatching is $O(k)$ (where $k$ is the number of listeners), completely eliminating the need to poll or iterate over all active quests when an event occurs.
- **Data-Driven Definitions:** Define your quests and states easily using Unreal's `UDataTable` and custom structs (`FQuestDataSimplified`).
- **Timeline-Driven Triggers:** Includes examples of integrating timeline-driven actors (like `ADoorActor`) with the quest system.

## Installation
1. Close your Unreal Engine Editor.
2. Create a `Plugins` folder in the root of your project directory if it doesn't exist.
3. Clone or copy the `QuestECSPlugin` folder into the `Plugins` folder.
4. Regenerate your Visual Studio project files (Right-click your `.uproject` -> Generate Visual Studio project files).
5. Open your project and compile. Ensure the plugin is enabled in `Edit -> Plugins`.

## Quick Start
1. Create a `UDataTable` using `FQuestDataSimplified`.
2. Define a Quest Tag and starting state.
3. In Blueprints or C++, call `UQuestSubsystem::StartQuest(QuestTag)`.
4. Fire events using `UQuestSubsystem::PublishEvent(GameplayTag)` to seamlessly advance your quest objectives without performance overhead.

## Scalability Notes
- The default chunk sizes are defined as `QUEST_CHUNK_SIZE = 256` and `OBJ_CHUNK_SIZE = 512`. 
- For games exceeding 10,000 concurrent active quests, consider extending the provided ParallelFor chunk iteration within the update loops.
