#include <algorithm>
#include <iostream>
#include <unordered_map>
#include <ctime>
#include <cmath>
#include <conio.h>
#include "Renderer.hpp"
#include "Animation.hpp"



using namespace hybriddisplay;

constexpr graphics::Resolution PRI_RES = {800,600};

int main() {
    display::Screen screen = display::Screen(PRI_RES,PRI_RES);
    screen.setWindowType(SDL_WINDOW_HIDDEN, true);
    screen.fillFramebuffer(graphics::Image<graphics::Colour>::load(fs::path("media/hds_splashscreen_grey.png")), {0.0f, 0.0f, 1.0f, 1.0f});
    screen.printBuffer();
    screen.setWindowType(SDL_WINDOW_HIDDEN, false);
    srand(time(NULL));
    
    threading::Pool pool = threading::Pool();
    
    uint32_t numViewports = pool.getNumThreads();
    std::vector<display::Viewport> viewports;
    std::pair<int, int> factors = {1, static_cast<int>(numViewports)};
    for (int i = std::sqrt(numViewports); i >= 1; --i) {
        if (numViewports % i == 0){
            factors = {i, static_cast<int>(numViewports) / i};
            break;
        }
    }

    for(int i = 0; i < factors.first; ++i)
    {
        for(int j = 0; j < factors.second; ++j)
        {
            const float areaX = static_cast<float>(i) / static_cast<float>(factors.first);
            const float areaY = static_cast<float>(j) / static_cast<float>(factors.second);
            const float areaWidth = 1.0f / static_cast<float>(factors.first);
            const float areaHeight = 1.0f / static_cast<float>(factors.second);
            viewports.push_back(screen.tieViewport(graphics::Region{areaX, areaY, areaWidth, areaHeight}, graphics::Region{0.0f, 0.0f, 1.0f, 1.0f}));
        }
    }
    
    rendering::Renderer renderer = rendering::Renderer(&pool);

    rendering::Camera camera = rendering::Camera(90.0f, 0.01f, 10.0f, 16.0f / 9.0f);
    camera.goTo(math::Vec3(0.0f, 0.0f, 3.2f));
    camera.pointTowards(math::Vec3(0.0f, 0.0f, -0.2f));
    graphics::Image<graphics::Colour> skybox = graphics::Image<graphics::Colour>(fs::path("skybox.png"));

    geometry::World mainWorld = geometry::World();
    geometry::World fpvWorld = geometry::World();
    rendering::Camera fpvCamera = rendering::Camera(90.0f, 0.01f, 10.0f, 16.0f / 9.0f);
    fpvCamera.goTo(math::Vec3(0.0f, 0.0f, 1.0f));
    fpvCamera.pointTowards(math::Vec3(0.0f, 0.0f, 0.0f));
    
    geometry::Model& cube = fpvWorld.addModel(geometry::Mesh::load(fs::path("model1/model1.obj")),math::Transform(math::Vec3(0.75f,-0.47,1),math::Vec3(0,0.0f,0),math::Vec3(0.1,0.1,0.1)));
    cube.transform.rotateYaw(90);
    cube.animation = graphics::Animation("model1/animation_03_magazineAction/animation.hdanim");
    geometry::Model& myModel = mainWorld.addModel(geometry::Mesh::load(fs::path("de_dust2-cs-map/de_dust2.obj")),math::Transform(math::Vec3(0,-2,-1),math::Vec3(),math::Vec3(0.005,0.005,0.005)));
    myModel.transform.rotatePitch(270);
    myModel.transform.rotateYaw(125);

    rendering::Camera shadowCamera = rendering::Camera(15.5f, 0.01f, 1000.0f, 1.0f);
    shadowCamera.goTo(math::Vec3(95.38284,43.213879,-5.485097));
    
    shadowCamera.pointTowards({0,0,0});
    renderer.shadow(screen, shadowCamera, mainWorld);


    SDL_Init(SDL_INIT_GAMEPAD);

    SDL_Gamepad *gamepad = nullptr;




    bool running = true;
    SDL_Event event;
    bool keys[SDL_SCANCODE_COUNT] = {};
    const uint64_t performanceFrequency = SDL_GetPerformanceFrequency();
    uint64_t previousFrameCounter = SDL_GetPerformanceCounter();
    uint64_t previousPresent = SDL_GetPerformanceCounter();
    uint64_t accumulatedFrameTime = 0;
    uint32_t measuredFrames = 0;
    constexpr uint32_t averageFrameCount = 4;
    float sensitivity = 0.2;
    float speed = 2.0f;
    constexpr float controllerRotationSpeed = 60.0f;
    constexpr float controllerMovementSpeed = 1.0f;
    bool mouseZooming = false;

    screen.setWindowRelativeMouseMode(true);
    while (running) {
        
        
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
                break;
            }
            if(event.type == SDL_EVENT_GAMEPAD_ADDED) {    
                if (!gamepad) {
                    gamepad = SDL_OpenGamepad(event.gdevice.which);
                    if(gamepad) {
                        std::cout << "Gamepad Connected" << std::endl;
                    }
                }
            }
            
            if(event.type == SDL_EVENT_GAMEPAD_REMOVED) {   
                if (gamepad && event.gdevice.which == SDL_GetGamepadID(gamepad)) {
                    SDL_CloseGamepad(gamepad);
                    gamepad = NULL;
                }
            }

            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                keys[event.key.scancode] = true;
                if (event.key.scancode == SDL_SCANCODE_ESCAPE) {
                    running = false;
                    break;
                }
            }

            if (event.type == SDL_EVENT_MOUSE_MOTION) {
                float dx = event.motion.xrel;
                float dy = event.motion.yrel;

                camera.rotate(
                    -dy * sensitivity,
                    -dx * sensitivity
                );
            }
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                if (event.button.button == SDL_BUTTON_RIGHT) {
                    mouseZooming = true;
                    sensitivity = 0.025;
                }
            }
            if (event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                if (event.button.button == SDL_BUTTON_RIGHT) {
                    mouseZooming = false;
                    sensitivity = 0.2;
                }
            }

            if (event.type == SDL_EVENT_KEY_UP) {
                keys[event.key.scancode] = false;
            }

        }


        if (!running) {
            break;
        }

        const uint64_t currentFrameCounter = SDL_GetPerformanceCounter();
        const float deltaSeconds = static_cast<float>(currentFrameCounter - previousFrameCounter) /
            static_cast<float>(performanceFrequency);
        previousFrameCounter = currentFrameCounter;
        mainWorld.updateAnimations(deltaSeconds);
        fpvWorld.updateAnimations(deltaSeconds);

        Sint16 raw_x = 0;
        Sint16 raw_y = 0;
        Sint16 raw_trigger = 0;
        if (gamepad) {
            raw_x = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTX);
            raw_y = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTY);
            raw_trigger = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
        }

        constexpr Sint16 DEADZONE = 8000;
        float move_x = (SDL_abs(raw_x) > DEADZONE) ? (raw_x / 32767.0f) : 0.0f;
        float move_y = (SDL_abs(raw_y) > DEADZONE) ? (raw_y / 32767.0f) : 0.0f;

        camera.rotate(
            -move_y * controllerRotationSpeed * deltaSeconds,
            -move_x * controllerRotationSpeed * deltaSeconds
        );

        if (gamepad) {
            raw_x = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX);
            raw_y = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTY);
        }

        move_x = (SDL_abs(raw_x) > DEADZONE) ? (raw_x / 32767.0f) : 0.0f;
        move_y = (SDL_abs(raw_y) > DEADZONE) ? (raw_y / 32767.0f) : 0.0f;

        camera.moveForward(-move_y * controllerMovementSpeed * deltaSeconds);
        camera.moveRight(move_x * controllerMovementSpeed * deltaSeconds);

        float zoomAmount = std::clamp(raw_trigger / 32767.0f, 0.0f, 1.0f);
        if (mouseZooming) {
            zoomAmount = 1.0f;
        }
        camera.setFov(90.0f - 80.0f * zoomAmount);
        fpvCamera.setFov(90.0f - 80.0f * zoomAmount);
    
        if(keys[SDL_SCANCODE_W]) {
            camera.moveForward(speed * deltaSeconds);
            screen.setWindowType(SDL_WINDOW_BORDERLESS, true);
        }
        if(keys[SDL_SCANCODE_S]) {
            camera.moveForward(-speed * deltaSeconds);
        }
        if(keys[SDL_SCANCODE_D]) {
            camera.moveRight(speed * deltaSeconds);
        }
        if(keys[SDL_SCANCODE_A]) {
            camera.moveRight(-speed * deltaSeconds);
        }
        bool on = keys[SDL_SCANCODE_P];
        if(keys[SDL_SCANCODE_Y]) {
            camera.moveForward(speed * deltaSeconds);
            screen.setWindowType(SDL_WINDOW_BORDERLESS, on);
        }
        if(keys[SDL_SCANCODE_U]) {
            screen.setWindowType(SDL_WINDOW_FULLSCREEN, on);
        }
        if(keys[SDL_SCANCODE_I]) {
            screen.setWindowType(SDL_WINDOW_RESIZABLE, on);
        }
        
        if(keys[SDL_SCANCODE_O]) {
            if(on) { screen.resizeRender(screen.getWindowRes()); }
            else {screen.resizeRender(PRI_RES);}
            for(display::Viewport& port : viewports) {
                port.recalculateBounds();
            }
        }
        if(keys[SDL_SCANCODE_0]) {
            std::cout << camera.getTransform().getPosition().to_string() << std::endl;
        }
        
        pool.wait();
        screen.clearFramebuffer();
        screen.clearZBuffer();
        renderer.skybox(viewports, camera, skybox);

        renderer.rasterize(viewports, camera, mainWorld);
        screen.clearZBuffer();
        renderer.rasterize(viewports, fpvCamera, fpvWorld);
        
        /*
        for(display::Viewport& viewport : viewports) {
            display::Viewport* viewportPtr = &viewport;
            
            pool.add([&renderer, viewportPtr](){ renderer.outlineViewport(*viewportPtr); });
        }*/
        screen.printBuffer();

        const uint64_t currentPresent = SDL_GetPerformanceCounter();
        accumulatedFrameTime += currentPresent - previousPresent;
        previousPresent = currentPresent;
        ++measuredFrames;

        if (measuredFrames == averageFrameCount) {
            const double averageMilliseconds =
                static_cast<double>(accumulatedFrameTime) * 1000.0 /
                (static_cast<double>(performanceFrequency) * measuredFrames);
            std::cout << "Average frame time: " << averageMilliseconds << " ms" << std::endl;
            accumulatedFrameTime = 0;
            measuredFrames = 0;
        }
    }

    screen.setWindowRelativeMouseMode(false);
    pool.stopWeak();

    return 0;
}