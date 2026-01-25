// Minimal example: create a GLFW window, initialize GLAD and ImGui, show ImGui demo
#include <iostream>
#include <cstdio>

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "imgui.h"
#include "backends/imgui_impl_glfw.h"
#include "backends/imgui_impl_opengl3.h"

#include "InputSystem.h"

static void glfw_error_callback(int error, const char* description)
{
	std::fprintf(stderr, "GLFW Error %d: %s\n", error, description);
}

void Tick(SRS::TypedContainer& worldContainer)
{
    SRS::TickingSystem tickingSystem;
    SRS::Future tickFuture = SRS::Schedule<SRS::TypedContainer, SRS::TickingSystem>::Process(worldContainer, tickingSystem);
    tickFuture.Wait();
}

int main(int argc, char** argv)
{
	(void)argc; (void)argv;

    SRS::TypedContainer worldContainer;
    [[maybe_unused]] auto [_, tickingSystem] = worldContainer.CreateSlice<SRS::TickingSystem>();
    [[maybe_unused]] auto [inputSystemSlice, inputSystem] = worldContainer.CreateSlice<InputSystem<SRS::LinearContainer>>();
    

	glfwSetErrorCallback(glfw_error_callback);
	if (!glfwInit()) {
		std::cerr << "Failed to initialize GLFW" << std::endl;
		return 1;
	}

	// GL 3.3 + GLSL 330
	const char* glsl_version = "#version 330 core";
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#if defined(__APPLE__)
	glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

	GLFWwindow* window = glfwCreateWindow(1280, 720, "Hiding Game - ImGui Demo", NULL, NULL);
	if (window == NULL) {
		std::cerr << "Failed to create GLFW window" << std::endl;
		glfwTerminate();
		return 1;
	}
	glfwMakeContextCurrent(window);
	glfwSwapInterval(1); // Enable vsync

	if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
		std::cerr << "Failed to initialize GLAD" << std::endl;
		return 1;
	}

	// Setup Dear ImGui context
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO(); (void)io;
	ImGui::StyleColorsDark();

	// Setup Platform/Renderer backends
	ImGui_ImplGlfw_InitForOpenGL(window, true);
	ImGui_ImplOpenGL3_Init(glsl_version);

	bool show_demo_window = true;

	// Main loop
	while (!glfwWindowShouldClose(window)) {
		glfwPollEvents();

        ImGuiIO& io = ImGui::GetIO();

        // Keyboard example: move when UI doesn't capture keyboard
        if (!io.WantCaptureKeyboard) {
            // TODO:
            if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) { /* move forward */ }
            if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) { /* move back */ }
            if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) glfwSetWindowShouldClose(window, GLFW_TRUE);
        }

        // Mouse example: app uses mouse when UI doesn't capture it
        double mouseX, mouseY;
        glfwGetCursorPos(window, &mouseX, &mouseY);
        if (!io.WantCaptureMouse) {
            if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) {
                // TODO:
                // handle left click in app (e.g., shoot, pick object)
            }
            // TODO:
            // use mouseX/mouseY for camera or gameplay when not captured by UI
        }

        Tick(worldContainer);

		// Start the Dear ImGui frame
		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplGlfw_NewFrame();
		ImGui::NewFrame();

		if (show_demo_window)
			ImGui::ShowDemoWindow(&show_demo_window);

		// Rendering
		ImGui::Render();
		int display_w, display_h;
		glfwGetFramebufferSize(window, &display_w, &display_h);
		glViewport(0, 0, display_w, display_h);
		glClearColor(0.1f, 0.12f, 0.14f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);

		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

		glfwSwapBuffers(window);
	}

	// Cleanup
	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplGlfw_Shutdown();
	ImGui::DestroyContext();

	glfwDestroyWindow(window);
	glfwTerminate();

	return 0;
}
