#include "Operator/Tickable.h"
#include "Operator/SystemBase.h"
#include "Math/Vector.h"

enum KeyEvent
{
    RIGHT = 0,
    LEFT,
    UP,
    DOWN
    ATTACK,
    DASH
}

struct KeyMapping
{
    KeyEvent event;
    int glfwKey;
}

struct MovementInput
{
    Float2 direction;
    bool dashHit;
    bool attackHit;
};

const std::vector<KeyMapping> g_defaultKeyMappings = {
    {KeyEvent::RIGHT, GLFW_KEY_RIGHT},
    {KeyEvent::LEFT, GLFW_KEY_LEFT},
    {KeyEvent::UP, GLFW_KEY_UP},
    {KeyEvent::DOWN, GLFW_KEY_DOWN},
    {KeyEvent::ATTACK, GLFW_KEY_X},
    {KeyEvent::DASH, GLFW_KEY_SHIFT}};

class InputSystem : public SRS::Tickable, SRS::SystemBase<InputSystem>
{
    const static Float2 moveDirectionVecTable[] = {
        Float2{1.0f, 0.0f},   // RIGHT
        Float2{-1.0f, 0.0f},  // LEFT
        Float2{0.0f, 1.0f},   // UP
        Float2{0.0f, -1.0f}   // DOWN
    }; 
    HashMap<KeyMapping> keyMappings;
public:
    void Process(TContainer& container)
    {
        Float2 moveDirection = Float2::Zero;
        bool dashHit = false;
        bool attackHit = false;
        for (int i = 0; i < container.size(); ++i)
        {
            if (keyMappings.Contains(container[i]))
            {
                KeyMapping opcode = keyMappings[container[i]].event;
                switch (opcode)
                {
                    case KeyEvent::RIGHT:
                        // handle right movement
                        moveDirection += moveDirectionVecTable[KeyEvent::RIGHT];
                        break;
                    case KeyEvent::LEFT:
                        // handle left movement
                        moveDirection += moveDirectionVecTable[KeyEvent::LEFT];
                        break;
                    case KeyEvent::UP:
                        // handle up movement
                        moveDirection += moveDirectionVecTable[KeyEvent::UP];
                        break;
                    case KeyEvent::DOWN:
                        // handle down movement 
                        moveDirection += moveDirectionVecTable[KeyEvent::DOWN];
                        break;
                    case KeyEvent::ATTACK:
                        // handle attack action
                        attackHit = true;
                        break;
                    case KeyEvent::DASH:
                        // handle dash action
                        dashHit = true;
                        break;
                }
            }
        }
        container.SetTemporalData<MovementInput>({moveDirection, dashHit, attackHit});
    }
}