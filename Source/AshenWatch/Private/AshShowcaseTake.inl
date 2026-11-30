// Included inside FRun (non-Shipping only). Film a camera move, not a series of camera cuts.
struct FTake { FString Name; FVector A, AtA, B, AtB; float Fov; int32 Frames; };
TArray<FTake> Takes;
int32 TakeIndex = 0, TakeFrame = -36;
bool bShowcaseTake = false;
bool LoadTakes()
{
    TArray<FString> Lines;
    FFileHelper::LoadFileToStringArray(Lines, *(Dir / TEXT("shots.csv")));
    for (const FString& L : Lines)
    {
        if (L.IsEmpty() || L.StartsWith(TEXT("#"))) continue;
        TArray<FString> V; L.ParseIntoArray(V, TEXT(","), false);
        if (V.Num()!=15 || V[0].IsEmpty() || !Algo::AllOf(V[0], [](TCHAR C){ return FChar::IsAlnum(C); })) return false;
        auto P=[&V](int I){return FVector(FCString::Atod(*V[I]), FCString::Atod(*V[I+1]), FCString::Atod(*V[I+2]));};
        const int32 Frames=FCString::Atoi(*V[14]);
        if (Frames<2 || Frames>1800) return false;
        Takes.Add({V[0],P(1),P(4),P(7),P(10),FCString::Atof(*V[13]),Frames});
    }
    return !Takes.IsEmpty();
}
void FilmTake(AAshPlayPawn& P,APlayerController& PC)
{
    if (FScreenshotRequest::IsScreenshotRequested()) return;
    if (!Takes.IsValidIndex(TakeIndex)) { End(PC,TEXT("PASS showcase moving-camera takes")); return; }
    const auto& ShotSpec=Takes[TakeIndex];
    if (!Camera.IsValid()) {
        Camera=P.GetWorld()->SpawnActor<ACameraActor>();
        if(!Camera.IsValid()){End(PC,TEXT("FAIL showcase camera"));return;}
        if(auto* HUD=PC.GetHUD()) HUD->bShowHUD=false;
        PC.SetViewTarget(Camera.Get());
    }
    if (TakeFrame==-36) {
        IFileManager::Get().MakeDirectory(*(Dir/ShotSpec.Name),true);
        if(PC.PlayerCameraManager) PC.PlayerCameraManager->SetGameCameraCutThisFrame();
    }
    const double T=FMath::Clamp(double(TakeFrame)/(ShotSpec.Frames-1),0.,1.);
    // Keep fluid momentum through each cut with a gentle orbital arc and subtle Steadicam breathing.
    const double U=T*.62+.38*T*T*(3.-2.*T);
    const FVector Chord=ShotSpec.B-ShotSpec.A;
    const FVector Side=FVector(-Chord.Y,Chord.X,0.).GetSafeNormal();
    const double Arc=FMath::Min(32.,Chord.Size2D()*.055)*FMath::Sin(PI*U);
    const FVector Eye=FMath::Lerp(ShotSpec.A,ShotSpec.B,U)+Side*Arc+FVector(0.,0.,Arc*.18);
    const FVector Target=FMath::Lerp(ShotSpec.AtA,ShotSpec.AtB,U);
    const double Sec=double(FMath::Max(0,TakeFrame))/30.;
    FRotator Rot=(Target-Eye).Rotation();
    Rot.Pitch+=0.15*FMath::Sin(Sec*1.9+TakeIndex);
    Rot.Yaw+=0.13*FMath::Cos(Sec*1.4+TakeIndex*1.7);
    Rot.Roll=0.22*FMath::Sin(Sec*1.2+TakeIndex*0.9);
    Camera->SetActorLocationAndRotation(Eye,Rot);
    FMinimalViewInfo GameView;P.CalcCamera(0.f,GameView);
    auto* C=Camera->GetCameraComponent();C->SetFieldOfView(ShotSpec.Fov-1.4f*float(U));C->PostProcessSettings=GameView.PostProcessSettings;
    if(TakeFrame>=0) FScreenshotRequest::RequestScreenshot(Dir/ShotSpec.Name/FString::Printf(TEXT("%04d.png"),TakeFrame),false,false,false,FIntRect(),true);
    if(++TakeFrame>=ShotSpec.Frames){++TakeIndex;TakeFrame=-36;}
}
