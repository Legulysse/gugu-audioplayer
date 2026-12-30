////////////////////////////////////////////////////////////////
// Header

#include "Gugu/Common.h"
#include "AudioPlayer.h"

////////////////////////////////////////////////////////////////
// Includes

#include "AudioPlayerVersion.h"

#include "Gugu/EngineVersion.h"
#include "Gugu/Engine.h"
#include "Gugu/Window/Window.h"
#include "Gugu/Resources/ManagerResources.h"
#include "Gugu/Audio/ManagerAudio.h"
#include "Gugu/System/Container.h"
#include "Gugu/System/Platform.h"
#include "Gugu/System/String.h"
#include "Gugu/Math/Random.h"
#include "Gugu/External/PugiXmlUtility.h"
#include "Gugu/External/ImGuiUtility.h"

#include <SFML/Audio/PlaybackDevice.hpp>
#include <SFML/System/String.hpp>

////////////////////////////////////////////////////////////////
// File Implementation

namespace gugu {
    
AudioPlayer::AudioPlayer()
    : m_refreshAudioDevices(true)
    , m_resetPanels(false)
    , m_isRunningPlaylist(false)
    , m_loopTrack(false)
    , m_loopAlbum(false)
    , m_currentAlbumIndex(system::InvalidIndex)
    , m_currentTrackIndex(system::InvalidIndex)
    , m_volume(0.5f)
{
}

AudioPlayer::~AudioPlayer()
{
}

void AudioPlayer::AppStart()
{
    RegisterEventHandler(GetGameWindow());

    // Additional ImGui Setup.
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    //io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;   // TODO: Does not seem supported by the SFML backend.
    io.ConfigWindowsResizeFromEdges = true;

    LoadUserSettings();
}

void AudioPlayer::AppStop()
{
    SaveUserSettings();
}

void AudioPlayer::LoadUserSettings()
{
    pugi::xml_document document;
    pugi::xml_parse_result result = document.load_file("User/Settings.xml");
    if (!result)
        return;

    pugi::xml_node nodeRoot = document.child("Settings");
    if (!nodeRoot)
        return;

    pugi::xml_node nodeLibrary = nodeRoot.child("Library");
    if (!nodeLibrary)
        return;

    m_libraryDirectory = nodeLibrary.attribute("path").value();
}

void AudioPlayer::SaveUserSettings()
{
    pugi::xml_document document;
    pugi::xml_node nodeRoot = document.append_child("Settings");
    pugi::xml_node nodeLibrary = nodeRoot.append_child("Library");

    nodeLibrary.append_attribute("path").set_value(m_libraryDirectory.c_str());

    EnsureDirectoryExists("User");
    document.save_file("User/Settings.xml");
}

void AudioPlayer::AppUpdateImGui(const DeltaTime& dt)
{
    // Main menu bar.
    bool openModalAbout = false;
    if (ImGui::BeginMainMenuBar())
    {
        if (ImGui::BeginMenu("Application"))
        {
            if (ImGui::MenuItem("About"))
            {
                openModalAbout = true;
            }

            ImGui::Separator();
            if (ImGui::MenuItem("Reset UI"))
            {
                m_resetPanels = true;
            }

            ImGui::Separator();
            if (ImGui::MenuItem("Quit", "Alt+F4"))
            {
                GetEngine()->StopMainLoop();
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Devices"))
        {
            if (m_refreshAudioDevices)
            {
                m_audioDevices = sf::PlaybackDevice::getAvailableDevices();
                m_refreshAudioDevices = false;
            }

            for (const auto& device : m_audioDevices)
            {
                bool selected = device == sf::PlaybackDevice::getDevice().value_or("");
                if (ImGui::MenuItem(device.c_str(), nullptr, selected))
                {
                    bool requestResult = sf::PlaybackDevice::setDevice(device);
                }
            }

            ImGui::EndMenu();
        }
        else
        {
            m_refreshAudioDevices = true;
        }

        ImGui::EndMainMenuBar();
    }

    if (openModalAbout)
    {
        ImGui::OpenPopup("About");
    }

    bool unused_open = true;
    if (ImGui::BeginPopupModal("About", &unused_open, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
    {
        ImGui::Text("gugu::AudioPlayer %s", GUGU_AUDIOPLAYER_VERSION);
        ImGui::Spacing();
        ImGui::Text("author: Legulysse");
        ImGui::Spacing();
        ImGui::Text("using gugu::Engine %s", GUGU_ENGINE_VERSION);

        ImGui::Spacing();
        if (ImGui::Button("Close"))
            ImGui::CloseCurrentPopup();

        ImGui::EndPopup();
    }

    // Docking panels ids.
    const char* dockspaceWindowName = "AudioPlayerDockSpace Window";
    const ImGuiID dockspace_id = ImGui::GetID("AudioPlayerDockSpace");

    // Begin Dockspace Window.
    ImGuiWindowFlags window_flags = /*ImGuiWindowFlags_MenuBar |*/ ImGuiWindowFlags_NoDocking;
    window_flags |= ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
    window_flags |= ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::SetNextWindowViewport(viewport->ID);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::Begin(dockspaceWindowName, false, window_flags);
    ImGui::PopStyleVar(3);

    // Editor panels preset.
    if (ImGui::DockBuilderGetNode(dockspace_id) == NULL || m_resetPanels)
    {
        m_resetPanels = false;

        ImGui::DockBuilderRemoveNode(dockspace_id); // Clear out existing layout
        ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_DockSpace); // Add empty node
        ImGui::DockBuilderSetNodeSize(dockspace_id, viewport->Size);

        ImGuiID dock_main_id = dockspace_id; // This variable will track the document node, however we are not using it here as we aren't docking anything into it.
        ImGuiID dock_id_left = ImGui::DockBuilderSplitNode(dock_main_id, ImGuiDir_Left, 0.20f, NULL, &dock_main_id);
        ImGuiID dock_id_right = ImGui::DockBuilderSplitNode(dock_main_id, ImGuiDir_Right, 0.20f, NULL, &dock_main_id);
        //ImGuiID dock_id_up = ImGui::DockBuilderSplitNode(dock_main_id, ImGuiDir_Up, 0.20f, NULL, &dock_main_id);
        ImGuiID dock_id_down = ImGui::DockBuilderSplitNode(dock_main_id, ImGuiDir_Down, 0.20f, NULL, &dock_main_id);

        ImGui::DockBuilderDockWindow("Play Controls", dock_id_down);
        ImGui::DockBuilderDockWindow("History", dock_id_right);
        ImGui::DockBuilderDockWindow("Library", dock_main_id);
        ImGui::DockBuilderDockWindow("Album", dock_main_id);
        ImGui::DockBuilderFinish(dockspace_id);
    }

    ImGuiDockNodeFlags dockspace_flags = ImGuiDockNodeFlags_None;
    ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), dockspace_flags);

    //----------------------------------------------

    UpdateLibrary();
    UpdateHistory();
    UpdateCurrentAlbum();
    UpdatePlayControls();

    // End Dockspace Window.
    ImGui::End();
}

void AudioPlayer::UpdateLibrary()
{
    size_t playRequestIndex = system::InvalidIndex;

    if (ImGui::Begin("Library", false))
    {
        ImGui::InputText("Directory", &m_libraryDirectory);

        if (ImGui::Button("Parse and Run Playlist"))
        {
            SaveUserSettings();
            ParseAndRunPlaylist();
        }

        ImGui::SameLine();
        if (ImGui::Button("Stop Playlist"))
        {
            gugu::GetAudio()->StopMusic(0.f);

            m_isRunningPlaylist = false;
            m_albumDirectories.clear();
            m_nextAlbumIndexes.clear();
            m_lastAlbumIndexes.clear();
            m_currentAlbumIndex = system::InvalidIndex;
            m_currentTrackIndex = system::InvalidIndex;
        }

        ImGui::SameLine();
        if (ImGui::Button("Open in Explorer"))
        {
            OpenFileExplorer(m_libraryDirectory);
        }

        ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY /* | ImGuiTableFlags_NoPadInnerX */;
        if (ImGui::BeginTable("Albums Table", 3, flags))
        {
            ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 30.f);
            ImGui::TableSetupColumn("play", ImGuiTableColumnFlags_WidthFixed, 36.f);
            ImGui::TableSetupColumn("album", ImGuiTableColumnFlags_WidthStretch, 0.f);
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableHeadersRow();

            // TODO: handle sort (ImGuiTableSortSpecs).
            ImGuiListClipper clipper;
            clipper.Begin((int)m_albumDirectories.size());
            while (clipper.Step())
            {
                for (int rowIndex = clipper.DisplayStart; rowIndex < clipper.DisplayEnd; rowIndex++)
                {
                    ImGui::PushID(rowIndex);

                    float row_min_height = 0.f;
                    ImGui::TableNextRow(ImGuiTableRowFlags_None, row_min_height);

                    if (rowIndex == clipper.DisplayStart)
                    {
                        // Setup ItemWidth once.
                        int headerIndex = 0;

                        ImGui::TableSetColumnIndex(headerIndex++);
                        ImGui::PushItemWidth(-1);
                        ImGui::TableSetColumnIndex(headerIndex++);
                        ImGui::PushItemWidth(-1);
                        ImGui::TableSetColumnIndex(headerIndex++);
                        ImGui::PushItemWidth(-1);
                    }

                    int columnIndex = 0;
                    ImGui::TableSetColumnIndex(columnIndex++);

                    char label[32];
                    sprintf(label, "%04d", rowIndex);
                    ImGui::Text(label);

                    ImGui::TableSetColumnIndex(columnIndex++);
                    if (ImGui::Button("Play"))
                    {
                        playRequestIndex = rowIndex;
                    }

                    ImGui::TableSetColumnIndex(columnIndex++);
                    ImGui::Text("%s", m_albumDirectories[rowIndex].directoryName_utf8.c_str());

                    ImGui::PopID();
                }
            }

            ImGui::EndTable();
        }
    }
    ImGui::End();

    if (playRequestIndex != system::InvalidIndex)
    {
        PlayAlbum(playRequestIndex);
    }
}

void AudioPlayer::UpdateHistory()
{
    if (ImGui::Begin("History", false))
    {
        ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY /* | ImGuiTableFlags_NoPadInnerX */;
        if (ImGui::BeginTable("Albums Table", 2, flags))
        {
            ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 30.f);
            ImGui::TableSetupColumn("album", ImGuiTableColumnFlags_WidthStretch, 0.f);
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableHeadersRow();

            ImGuiListClipper clipper;
            clipper.Begin((int)m_lastAlbumIndexes.size());
            while (clipper.Step())
            {
                for (int rowIndex = clipper.DisplayStart; rowIndex < clipper.DisplayEnd; rowIndex++)
                {
                    ImGui::PushID(rowIndex);

                    float row_min_height = 0.f;
                    ImGui::TableNextRow(ImGuiTableRowFlags_None, row_min_height);

                    if (rowIndex == clipper.DisplayStart)
                    {
                        // Setup ItemWidth once.
                        int headerIndex = 0;

                        ImGui::TableSetColumnIndex(headerIndex++);
                        ImGui::PushItemWidth(-1);
                        ImGui::TableSetColumnIndex(headerIndex++);
                        ImGui::PushItemWidth(-1);
                    }

                    int columnIndex = 0;
                    ImGui::TableSetColumnIndex(columnIndex++);

                    char label[32];
                    sprintf(label, "%04d", rowIndex);
                    ImGui::Text(label);

                    ImGui::TableSetColumnIndex(columnIndex++);
                    ImGui::Text("%s", m_albumDirectories[m_lastAlbumIndexes[rowIndex]].directoryName_utf8.c_str());

                    ImGui::PopID();
                }
            }

            ImGui::EndTable();
        }
    }
    ImGui::End();
}

void AudioPlayer::UpdateCurrentAlbum()
{
    if (ImGui::Begin("Album", false))
    {
        if (m_currentAlbumIndex != system::InvalidIndex)
        {
            ImGui::Text("Album : %s", m_albumDirectories[m_currentAlbumIndex].directoryName_utf8.c_str());
            ImGui::Spacing();

            ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY /* | ImGuiTableFlags_NoPadInnerX */;
            if (ImGui::BeginTable("Album Tracks Table", 2, flags))
            {
                ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 30.f);
                ImGui::TableSetupColumn("track", ImGuiTableColumnFlags_WidthStretch, 0.f);
                ImGui::TableSetupScrollFreeze(0, 1);
                ImGui::TableHeadersRow();

                for (size_t rowIndex = 0; rowIndex < m_albumDirectories[m_currentAlbumIndex].files.size(); ++rowIndex)
                {
                    ImGui::PushID((int)rowIndex);

                    float row_min_height = 0.f;
                    ImGui::TableNextRow(ImGuiTableRowFlags_None, row_min_height);

                    if (rowIndex == 0)
                    {
                        // Setup ItemWidth once.
                        int headerIndex = 0;

                        ImGui::TableSetColumnIndex(headerIndex++);
                        ImGui::PushItemWidth(-1);
                        ImGui::TableSetColumnIndex(headerIndex++);
                        ImGui::PushItemWidth(-1);
                    }

                    int columnIndex = 0;
                    ImGui::TableSetColumnIndex(columnIndex++);

                    char label[32];
                    sprintf(label, "%04zu", rowIndex);
                    ImGui::Text(label);

                    ImGui::TableSetColumnIndex(columnIndex++);
                    ImGui::Text("%s", m_albumDirectories[m_currentAlbumIndex].fileNames_utf8[rowIndex].c_str());

                    ImGui::PopID();
                }

                ImGui::EndTable();
            }
        }
    }
    ImGui::End();
}

void AudioPlayer::UpdatePlayControls()
{
    if (ImGui::Begin("Play Controls", false))
    {
        if (ImGui::SliderFloat("Volume", &m_volume, 0.f, 1.f))
        {
            if (GetAudio()->GetCurrentMusicInstance(0))
            {
                GetAudio()->GetCurrentMusicInstance(0)->SetVolume(m_volume);
            }
        }

        ImGui::Spacing();
        ImGui::Spacing();

        if (m_isRunningPlaylist)
        {
            // Handle track transition when current track ends.
            gugu::MusicInstance* musicInstance = gugu::GetAudio()->GetCurrentMusicInstance(0);
            if (!musicInstance)
            {
                if (m_loopTrack)
                {
                    PlayAlbumTrack(m_currentTrackIndex);
                }
                else
                {
                    PlayNextAlbumTrack();
                }

                // Handle album transition when running album ends.
                musicInstance = gugu::GetAudio()->GetCurrentMusicInstance(0);
                if (!musicInstance)
                {
                    if (m_loopAlbum)
                    {
                        PlayAlbum(m_currentAlbumIndex);
                    }
                    else
                    {
                        RunNextPlaylistAlbum();
                    }

                    // Retrieve the selected track.
                    musicInstance = gugu::GetAudio()->GetCurrentMusicInstance(0);
                }
            }

            // Default Track/Album controls.
            if (musicInstance)
            {
                sf::Time offset = musicInstance->GetPlayOffset();
                sf::Time duration = musicInstance->GetDuration();

                // TODO:
                // - I could add a gugu::StringDurationFormat with bit flags on which components to consider, and separator options.
                // - I could also add a gugu::Duration type in the engine.
                //   - It would convert from a sf::Time and break down duration components (h, m, s, ms) (like the tm type from std).
                //   - Another use could be to provide helpers for cooldowns operations (decrement + check zero).
                //   - StringDurationFormat could directly use sf::Time, a new dedicated type is not necessarily useful right now.
                int offsetSeconds = (int)offset.asSeconds();
                int offsetMinutes = offsetSeconds / 60;
                int offsetHours = offsetMinutes / 60;
                offsetSeconds = offsetSeconds % 60;
                offsetMinutes = offsetMinutes % 60;

                int durationSeconds = (int)duration.asSeconds();
                int durationMinutes = durationSeconds / 60;
                int durationHours = durationMinutes / 60;
                durationSeconds = durationSeconds % 60;
                durationMinutes = durationMinutes % 60;

                ImGui::Text("Album : %s", m_albumDirectories[m_currentAlbumIndex].directoryName_utf8.c_str());
                ImGui::Text("Track : %s", m_albumDirectories[m_currentAlbumIndex].fileNames_utf8[m_currentTrackIndex].c_str());
                if (durationHours > 0)
                {
                    ImGui::Text(StringFormat("Time : {0}:{1}:{2} / {3}:{4}:{5}"
                        , offsetHours, StringNumberFormat(offsetMinutes, 2), StringNumberFormat(offsetSeconds, 2)
                        , durationHours, StringNumberFormat(durationMinutes, 2), StringNumberFormat(durationSeconds, 2)
                    ).c_str());
                }
                else
                {
                    ImGui::Text(StringFormat("Time : {0}:{1} / {2}:{3}"
                        , StringNumberFormat(offsetMinutes, 2), StringNumberFormat(offsetSeconds, 2)
                        , StringNumberFormat(durationMinutes, 2), StringNumberFormat(durationSeconds, 2)
                    ).c_str());
                }

                int seekPosition = offset.asMilliseconds();
                if (ImGui::SliderInt("Seek", &seekPosition, 0, duration.asMilliseconds(), ""))
                {
                    musicInstance->SetPlayOffset(sf::milliseconds(seekPosition));
                }

                ImGui::Spacing();

                if (musicInstance->IsPaused())
                {
                    if (ImGui::Button("Resume Track"))
                    {
                        musicInstance->Play();
                    }
                }
                else
                {
                    if (ImGui::Button("Pause Track"))
                    {
                        musicInstance->Pause();
                    }
                }

                ImGui::SameLine();
                if (ImGui::Button("Next Track"))
                {
                    PlayNextAlbumTrack();
                }

                ImGui::SameLine();
                if (ImGui::Button("Next Album"))
                {
                    gugu::GetAudio()->StopMusic(0.f);

                    RunNextPlaylistAlbum();
                }

                ImGui::SameLine();
                ImGui::Checkbox("Loop Track", &m_loopTrack);

                ImGui::SameLine();
                ImGui::Checkbox("Loop Album", &m_loopAlbum);
            }
        }
    }
    ImGui::End();
}

bool AudioPlayer::OnSFEvent(const sf::Event& event)
{
    if (!EventListener::OnSFEvent(event))
        return false;

    return true;
}

void AudioPlayer::ParseAndRunPlaylist()
{
    gugu::GetAudio()->StopMusic(0.f);

    m_isRunningPlaylist = false;
    m_albumDirectories.clear();
    m_nextAlbumIndexes.clear();
    m_lastAlbumIndexes.clear();
    m_currentAlbumIndex = system::InvalidIndex;
    m_currentTrackIndex = system::InvalidIndex;

    // Discover album directories.
    std::vector<FileInfo> files;
    GetFiles(m_libraryDirectory, files, true);

    std::map<std::string_view, size_t> existingDirectories;
    for (size_t i = 0; i < files.size(); ++i)
    {
        if (files[i].HasExtension("wav")
            || files[i].HasExtension("ogg")
            || files[i].HasExtension("flac")
            || files[i].HasExtension("mp3"))
        {
            std::string_view directoryPath = files[i].GetDirectoryPath_utf8();
            size_t directoryIndex = system::InvalidIndex;

            auto it = existingDirectories.find(directoryPath);
            if (it == existingDirectories.end())
            {
                directoryIndex = m_albumDirectories.size();
                existingDirectories.insert(it, std::make_pair(directoryPath, directoryIndex));

                AlbumDirectory newAlbumDirectory;
                newAlbumDirectory.directoryName_utf8 = directoryPath;

                m_albumDirectories.push_back(newAlbumDirectory);
                m_nextAlbumIndexes.push_back(directoryIndex);
            }
            else
            {
                directoryIndex = it->second;
            }

            m_albumDirectories[directoryIndex].files.push_back(files[i]);
        }
    }

    // Cache some data
    for (size_t i = 0; i < m_albumDirectories.size(); ++i)
    {
        m_albumDirectories[i].fileNames_utf8.resize(m_albumDirectories[i].files.size());

        for (size_t ii = 0; ii < m_albumDirectories[i].files.size(); ++ii)
        {
            m_albumDirectories[i].fileNames_utf8[ii] = m_albumDirectories[i].files[ii].GetFileName_utf8();
        }
    }

    RunNextPlaylistAlbum();
}

void AudioPlayer::RunNextPlaylistAlbum()
{
    if (!m_albumDirectories.empty())
    {
        // Select the next album index.
        if (m_nextAlbumIndexes.empty())
        {
            for (size_t index = 0; index < m_albumDirectories.size(); ++index)
            {
                m_nextAlbumIndexes.push_back(index);
            }
        }

        size_t randomIndex = GetRandom(m_nextAlbumIndexes.size());
        size_t nextIndex = m_nextAlbumIndexes[randomIndex];

        bool isReset = m_nextAlbumIndexes.size() == m_albumDirectories.size();
        if (isReset && m_nextAlbumIndexes.size() > 1 && nextIndex == m_currentAlbumIndex)
        {
            // If we are starting a new loop of a list of albums, ensure we dont replay the very last album played.
            randomIndex = randomIndex + 1 < m_nextAlbumIndexes.size() ? randomIndex + 1 : 0;
            nextIndex = m_nextAlbumIndexes[randomIndex];
        }

        // Load the new album.
        PlayAlbum(nextIndex);
    }
}

void AudioPlayer::PlayAlbum(size_t albumIndex)
{
    if (!m_albumDirectories.empty() && albumIndex >= 0 && albumIndex < m_albumDirectories.size())
    {
        // Remove from pending albums.
        StdVectorRemoveFirst(m_nextAlbumIndexes, albumIndex);

        // Update album history.
        if (m_lastAlbumIndexes.empty() || m_lastAlbumIndexes.back() != albumIndex)
        {
            m_lastAlbumIndexes.push_back(albumIndex);
        }

        // Setup play.
        m_isRunningPlaylist = true;
        m_currentAlbumIndex = albumIndex;
        m_currentTrackIndex = system::InvalidIndex;

        PlayAlbumTrack(0);
    }
}

void AudioPlayer::PlayNextAlbumTrack()
{
    if (!m_albumDirectories.empty()
        && m_currentAlbumIndex >= 0 && m_currentAlbumIndex < m_albumDirectories.size()
        && m_albumDirectories[m_currentAlbumIndex].files.size() > 0)
    {
        size_t nextTrackIndex = m_currentTrackIndex + 1;

        if (nextTrackIndex >= m_albumDirectories[m_currentAlbumIndex].files.size())
        {
            if (m_loopAlbum)
            {
                PlayAlbumTrack(0);
            }
            else
            {
                RunNextPlaylistAlbum();
            }
        }
        else
        {
            PlayAlbumTrack(nextTrackIndex);
        }
    }
}

void AudioPlayer::PlayAlbumTrack(size_t trackIndex)
{
    if (!m_albumDirectories.empty()
        && m_currentAlbumIndex >= 0 && m_currentAlbumIndex < m_albumDirectories.size())
    {
        if (trackIndex >= 0 && trackIndex < m_albumDirectories[m_currentAlbumIndex].files.size())
        {
            m_currentTrackIndex = trackIndex;

            std::string resourceID = std::string(m_albumDirectories[m_currentAlbumIndex].files[m_currentTrackIndex].GetFilePath_utf8());
            gugu::FileInfo fileInfo = gugu::FileInfo::FromString_utf8(resourceID);

            //TODO: handle files outside of ressources ? Wait for similar update in Editor to see how to do this.
            if (!gugu::GetResources()->HasResource(resourceID))
            {
                gugu::GetResources()->RegisterResourceInfo(resourceID, fileInfo);
            }

            gugu::AudioClip* audioClip = gugu::GetResources()->GetAudioClip(resourceID);
            if (audioClip)
            {
                gugu::MusicParameters params;
                params.audioClip = audioClip;
                params.audioClipId = resourceID;
                params.volume = m_volume;
                params.fadeIn = 0.0f;
                params.fadeOut = 0.0f;

                gugu::GetAudio()->PlayMusic(params);
            }
        }
    }
}

}   //namespace gugu
