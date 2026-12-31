// SPDX-License-Identifier: GPL-3.0-or-later
using System;
using System.IO;
using UnityEditor;
using UnityEditor.Build.Reporting;
using UnityEditor.SceneManagement;
using UnityEngine;

// Produce a clean, local reference pair. The experiment only reads the
// exported libraries. This is not a build step for a game or a patched APK.
public static class ExportReference
{
    public static void Run()
    {
        if (Application.unityVersion != "2019.4.41f2" ||
            EditorUserBuildSettings.activeBuildTarget != BuildTarget.Android)
            throw new InvalidOperationException("Use Unity 2019.4.41f2 with Android support.");

        PlayerSettings.companyName = "OpenARM64";
        PlayerSettings.productName = "ABI Reference";
        PlayerSettings.SetApplicationIdentifier(BuildTargetGroup.Android, "org.openarm64.reference");
        PlayerSettings.SetScriptingBackend(BuildTargetGroup.Android, ScriptingImplementation.IL2CPP);
        PlayerSettings.SetApiCompatibilityLevel(BuildTargetGroup.Android, ApiCompatibilityLevel.NET_4_6);
        PlayerSettings.stripEngineCode = false;
        PlayerSettings.Android.targetArchitectures = AndroidArchitecture.ARM64;
        PlayerSettings.Android.minSdkVersion = AndroidSdkVersions.AndroidApiLevel24;
        EditorUserBuildSettings.exportAsGoogleAndroidProject = true;

        const string path = "Assets/Empty.unity";
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        if (!EditorSceneManager.SaveScene(scene, path))
            throw new IOException("Cannot save reference scene.");

        string destination = Path.Combine(Directory.GetParent(Application.dataPath).Parent.FullName, "export");
        var report = BuildPipeline.BuildPlayer(new BuildPlayerOptions {
            scenes = new[] { path }, target = BuildTarget.Android,
            locationPathName = destination, options = BuildOptions.None
        });
        if (report.summary.result != BuildResult.Succeeded)
            throw new InvalidOperationException("Reference export failed.");
        Debug.Log("OAM_REFERENCE_READY " + destination);
    }
}
