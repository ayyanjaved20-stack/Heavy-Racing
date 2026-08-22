# Heavy Racing 🏎️

**Heavy Racing** is a 2D arcade-style racing game built in **C++ using SFML**. The game focuses on fast-paced driving, avoiding traffic, building a high score, and gradually increasing the challenge as the race continues.

The project was built from scratch as a hands-on game development project, with a focus on learning how game loops, movement, collision detection, asset management, and game states come together to create a complete playable experience.

## 🎮 Gameplay

![Heavy Racing Gameplay](demos/gameplay.gif)

Heavy Racing puts the player on a busy road with traffic approaching from ahead. The objective is simple: **stay on the road, avoid collisions, and survive for as long as possible while chasing a higher score.**

The game also includes a high-score system, allowing players to keep track of their best runs.

## ✨ Features

* 🏎️ Player-controlled racing car
* 🚗 Multiple NPC traffic vehicles
* 💥 Collision and crash handling
* 🌴 Layered 2D racing environment
* 🌫️ Smoke effects
* ☀️ Environmental visual elements
* 🏆 High-score tracking
* 🎮 Real-time keyboard controls
* ⚡ Fast arcade-style gameplay

## 🕹️ Controls

| Key       | Action        |
| --------- | ------------- |
| `W` / `↑` | Move forward  |
| `S` / `↓` | Move backward |
| `A` / `←` | Move left     |
| `D` / `→` | Move right    |
| `ESC`     | Exit          |

## 📸 Screenshots

### Start Screen

![Heavy Racing Start Screen](demos/start%20screen.png)

### Gameplay

![Heavy Racing Gameplay](demos/gameplay.gif)

you can see the mp4 file in the demos folder

### Game Over

![Heavy Racing Game Over](demos/gameover.png)

## 🛠️ Built With

* **C++** — Core programming language
* **SFML** — Graphics, window management, input, and game functionality
* **PNG assets** — Game visuals and sprites

## 📁 Project Structure

```text
Heavy-Racing/
│
├── assets/
│   ├── back.png
│   ├── buildings.png
│   ├── npc car 1.png
│   ├── npc car 2.png
│   ├── npc car 3.png
│   ├── npc car 4.png
│   ├── palm-tree.png
│   ├── palms.png
│   ├── player.png
│   ├── Smoke Frame 2.png
│   ├── special car.png
│   └── sun.png
│
├── demos/
│   ├── demo.mp4
│   ├── gameplay.gif
│   ├── gameover.png
│   └── start screen.png
│
├── .gitignore
├── AGENTS.md
├── highscore.txt
└── main.cpp
```

## 🚀 Running the Game

### Download and Play

The easiest way to play is to download the latest compiled release from the repository's **Releases** section.

Once downloaded, keep the executable and `assets` folder together, then launch the game.

### Build From Source

To build Heavy Racing yourself, you'll need:

* A C++ compiler
* SFML
* A development environment such as Visual Studio or VS Code

Clone the repository:

```bash
git clone https://github.com/ayyanjaved20-stack/Heavy-Racing.git
cd Heavy-Racing
```

Configure SFML for your compiler and build `main.cpp`.

Make sure the `assets` folder remains next to the compiled executable, as the game loads its resources using relative paths.

## 🧠 What I Learned

Building Heavy Racing provided practical experience with several areas of C++ game development:

* Building and managing a real-time game loop
* Handling keyboard input
* Moving and positioning sprites
* Loading and managing textures
* Implementing collision detection
* Creating NPC traffic behaviour
* Managing game states
* Implementing a scoring and high-score system
* Working with SFML
* Organizing assets for a complete playable project

## 🔮 Future Improvements

Some ideas for future versions include:

* [ ] Multiple playable tracks
* [ ] More vehicle types
* [ ] Improved NPC traffic behaviour
* [ ] Sound effects and background music
* [ ] More visual effects
* [ ] Difficulty levels
* [ ] Pause menu
* [ ] Additional game modes
* [ ] Improved menus and UI
* [ ] Packaged Windows release

## 🎨 Assets

The game uses 2D assets for its vehicles, environment, effects, and other visual elements.

If the project is distributed publicly, the licensing and attribution requirements of any third-party assets should be followed.



## 👨‍💻 Author

**Ayyan Javed**

[GitHub](https://github.com/ayyanjaved20-stack)

Built with **C++, SFML, and a lot of experimenting.**

---

⭐ If you enjoyed the project, feel free to explore the source code and check out the gameplay demo above.
