#include "StdInc.h"
#ifdef NOTSA_STATEHASH
#include "portable/statehash.h"
#define BUOY28(tag, names, ...) notsa::rr::BootLog28Buoy(tag, names, { __VA_ARGS__ }) // BOOTLOG28 (log only)
#else
#define BUOY28(...)
#endif

#include "Buoyancy.h"

NOTSA_GLOBAL(mod_Buoyancy, 0xC1C890, (cBuoyancy), {}); VALIDATE_SIZE(mod_Buoyancy, 208);

void cBuoyancy::InjectHooks()
{
    RH_ScopedClass(cBuoyancy);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(ProcessBuoyancy, 0x6C3EF0);
    RH_ScopedInstall(ProcessBuoyancyBoat, 0x6C3030);
    RH_ScopedInstall(CalcBuoyancyForce, 0x6C2750);
    RH_ScopedInstall(PreCalcSetup, 0x6C2B90);
    RH_ScopedInstall(AddSplashParticles, 0x6C34E0);
    RH_ScopedInstall(SimpleCalcBuoyancy, 0x6C3B00);
    RH_ScopedInstall(SimpleSumBuoyancyData, 0x6C2970);
    RH_ScopedInstall(FindWaterLevel, 0x6C2810);
    RH_ScopedInstall(FindWaterLevelNorm, 0x6C28C0);
}

// 0x6C3EF0
bool cBuoyancy::ProcessBuoyancy(CPhysical* entity, float fBuoyancy, CVector* vecBuoyancyTurnPoint, CVector* vecBuoyancyForce) {
    CVector& entityPosition = entity->GetPosition();
    if (!CWaterLevel::GetWaterLevel(entityPosition, m_fWaterLevel, entity->physicalFlags.bTouchingWater)) {
        return false;
    }

    m_EntityMatrix = *entity->m_matrix;
    PreCalcSetup(entity, fBuoyancy);
    if (entity->GetIsTypePed()) {
        entity->GetColModel(); // for some reason, this is here?

        m_bInWater = true;
        m_fEntityWaterImmersion = (m_fWaterLevel - entityPosition.z + 1.0F) * std::bit_cast<float>(0x3F06BCA2u); // 0x6C3F8D: a multiplication by the float 1 / 1.9 (0x871664), not a division
        if (m_fEntityWaterImmersion > 1.0F) { // clamp
            m_fEntityWaterImmersion = 1.0F;
        } else if (m_fEntityWaterImmersion < 0.0F) {
            m_fEntityWaterImmersion = 0.0F;
            m_bInWater = false;
        }

        m_vecTurnPoint = CVector{};
        if (m_fEntityWaterImmersion > 0.0F && m_fEntityWaterImmersion < 1.0F) {
            const CVector dir = -entity->GetForwardVector();
            const CVector vec = CVector(0.0F, 0.0F, m_fWaterLevel - entityPosition.z);
            cBuoyancy::AddSplashParticles(entity, vec, vec, dir, true);
        }
    } else {
        SimpleCalcBuoyancy(entity);
    }

    bool bCalcBuoyancyForce = CalcBuoyancyForce(entity, vecBuoyancyTurnPoint, vecBuoyancyForce);
    if (m_bProcessingBoat || bCalcBuoyancyForce) {
        return true;
    }

    return false;
}

// 0x6C3030
bool cBuoyancy::ProcessBuoyancyBoat(CVehicle* vehicle, float fBuoyancy, CVector* vecBuoyancyTurnPoint, CVector* vecBuoyancyForce, bool bUnderwater) {
    const CVector& entityPosition = vehicle->GetPosition();
    if (!CWaterLevel::GetWaterLevel(entityPosition, m_fWaterLevel, vehicle->physicalFlags.bTouchingWater)) {
        return false;
    }

    m_EntityMatrix = *vehicle->m_matrix;
    PreCalcSetup(vehicle, fBuoyancy);
    float fBoundingHeight = m_vecBoundingMax.z - m_vecBoundingMin.z;
    auto fBoatHeightRatio = 1.0F / (fBoundingHeight * 9.0F);
    BUOY28("bb.in", "model,posx,posy,posz,rx,ry,rz,fx,fy,fz,ux,uy,uz,water,buoyConst,buoy,minx,miny,minz,maxx,maxy,maxz,offx,offy,offz,initZ,mvx,mvy,mvz,tsx,tsy,tsz,touchW,underW,ratio,timeStep,mass,turnMass", (float)vehicle->GetModelIndex(), entityPosition.x, entityPosition.y, entityPosition.z, m_EntityMatrix.GetRight().x, m_EntityMatrix.GetRight().y, m_EntityMatrix.GetRight().z, m_EntityMatrix.GetForward().x, m_EntityMatrix.GetForward().y, m_EntityMatrix.GetForward().z, m_EntityMatrix.GetUp().x, m_EntityMatrix.GetUp().y, m_EntityMatrix.GetUp().z, m_fWaterLevel, fBuoyancy, m_fBuoyancy, m_vecBoundingMin.x, m_vecBoundingMin.y, m_vecBoundingMin.z, m_vecBoundingMax.x, m_vecBoundingMax.y, m_vecBoundingMax.z, m_vecCenterOffset.x, m_vecCenterOffset.y, m_vecCenterOffset.z, m_vecInitialZPos.z, vehicle->m_vecMoveSpeed.x, vehicle->m_vecMoveSpeed.y, vehicle->m_vecMoveSpeed.z, vehicle->m_vecTurnSpeed.x, vehicle->m_vecTurnSpeed.y, vehicle->m_vecTurnSpeed.z, vehicle->physicalFlags.bTouchingWater ? 1.f : 0.f, bUnderwater ? 1.f : 0.f, fBoatHeightRatio, CTimer::GetTimeStep(), vehicle->m_fMass, vehicle->m_fTurnMass);

    // 0x6C30D0: the exe accumulates the sample coordinates (x += offset.x per outer step, y += offset.y per inner step)
    float fAccX = m_vecBoundingMin.x;
    for (int32 iXMult = 0; iXMult < 3; ++iXMult, fAccX = fAccX + m_vecCenterOffset.x) {
        float fAccY = m_vecBoundingMin.y;
        for (int32 iYMult = 0; iYMult < 3; ++iYMult, fAccY = fAccY + m_vecCenterOffset.y) {
            auto fCurrentX = fAccX;
            auto fCurrentY = fAccY;
            CVector vecCurPoint(fCurrentX, fCurrentY, 0.0F);

            auto vecWaveNormal = CVector(0.0F, 0.0F, 1.0F);
            tWaterLevel eState;
            FindWaterLevelNorm(m_vecInitialZPos, &vecCurPoint, &eState, &vecWaveNormal);

            auto fThird = 1.0F / 3.0F;
            vecWaveNormal.z += 2.0F;
            vecWaveNormal *= fThird;

            switch (vehicle->GetModelIndex()) {
            case MODEL_SQUALO:
            case MODEL_SPEEDER:
            case MODEL_JETMAX:
            case MODEL_LAUNCH:
                fPointVolMultiplier = afBoatVolumeDistributionSpeed[iYMult][iXMult];
                break;
            case MODEL_COASTG:
            case MODEL_DINGHY:
                fPointVolMultiplier = afBoatVolumeDistributionDinghy[iYMult][iXMult];
                break;
            case MODEL_MARQUIS:
                fPointVolMultiplier = afBoatVolumeDistributionSail[iYMult][iXMult];
                break;
            default:
                fPointVolMultiplier = afBoatVolumeDistribution[iYMult][iXMult];
                break;
            }

            BUOY28("bb.pt", "ix,iy,x,y,offx,offy,offz,state,nx,ny,nz,volMul", (float)iXMult, (float)iYMult, fCurrentX, fCurrentY, vecCurPoint.x, vecCurPoint.y, vecCurPoint.z, (float)(int)eState, vecWaveNormal.x, vecWaveNormal.y, vecWaveNormal.z, fPointVolMultiplier);
            if (eState == tWaterLevel::COMPLETELY_ABOVE_WATER)
                continue;

            auto fAddedDistToSurface = SimpleSumBuoyancyData(&vecCurPoint, eState);
            auto fCurBuoyancy = CTimer::GetTimeStep() * m_fBuoyancy;
            auto fPointContribution = fCurBuoyancy * (fAddedDistToSurface * fBoatHeightRatio);

            CVector vecOffset(fCurrentX, fCurrentY, 0.0F);
            CVector vecTransformedPos = vehicle->GetMatrix().TransformVector(vecOffset);

            CVector vecSpeedAtPoint = vehicle->GetSpeed(vecTransformedPos);
            auto handling = vehicle->m_pHandlingData;
            auto fWavePower = 1.0F - DotProduct(vecSpeedAtPoint, vecWaveNormal) * handling->m_fSuspensionDampingLevel;
            fWavePower = std::max(fWavePower, 0.0F);
            fWavePower *= fPointContribution;
            vecBuoyancyForce->z += fWavePower;
            BUOY28("bb.pf", "ix,iy,sumDist,pointContrib,spx,spy,spz,wavePower,forceZ,immersion,tpx,tpy,tpz,inWater", (float)iXMult, (float)iYMult, fAddedDistToSurface, fPointContribution, vecSpeedAtPoint.x, vecSpeedAtPoint.y, vecSpeedAtPoint.z, fWavePower, vecBuoyancyForce->z, m_fEntityWaterImmersion, m_vecTurnPoint.x, m_vecTurnPoint.y, m_vecTurnPoint.z, m_bInWater ? 1.f : 0.f);

            if (!bUnderwater) {
                auto vecTurnForceAtPoint = vecWaveNormal * fWavePower;
                CVector vecAppliedForcePoint = m_EntityMatrix.TransformVector(vecCurPoint);
                vehicle->ApplyTurnForce(vecTurnForceAtPoint, vecAppliedForcePoint);
            }
        }
    }

    m_fEntityWaterImmersion *= fBoatHeightRatio;
    BUOY28("bb.out", "immersion,tpLx,tpLy,tpLz,tpx,tpy,tpz,forcex,forcey,forcez,inWater,procBoat,tsx,tsy,tsz,mvx,mvy,mvz", m_fEntityWaterImmersion, m_vecTurnPoint.x, m_vecTurnPoint.y, m_vecTurnPoint.z, vecBuoyancyTurnPoint->x, vecBuoyancyTurnPoint->y, vecBuoyancyTurnPoint->z, vecBuoyancyForce->x, vecBuoyancyForce->y, vecBuoyancyForce->z, m_bInWater ? 1.f : 0.f, m_bProcessingBoat ? 1.f : 0.f, vehicle->m_vecTurnSpeed.x, vehicle->m_vecTurnSpeed.y, vehicle->m_vecTurnSpeed.z, vehicle->m_vecMoveSpeed.x, vehicle->m_vecMoveSpeed.y, vehicle->m_vecMoveSpeed.z);
    *vecBuoyancyTurnPoint = m_EntityMatrix.TransformVector(m_vecTurnPoint);

    if (m_bProcessingBoat)
        return true;

    return m_bInWater;
}

bool cBuoyancy::CalcBuoyancyForce(CPhysical* entity, CVector* vecBuoyancyTurnPoint, CVector* vecBuoyancyForce)
{
    if (!m_bInWater)
        return false;

    *vecBuoyancyTurnPoint = m_EntityMatrix.TransformVector(m_vecTurnPoint);
    auto fCurrentBuoyancy = m_fEntityWaterImmersion * m_fBuoyancy * CTimer::GetTimeStep();
    vecBuoyancyForce->Set(0.0F, 0.0F, fCurrentBuoyancy);

    float fMoveForceZ = entity->m_fMass * entity->m_vecMoveSpeed.z;
    if (!(fMoveForceZ > fCurrentBuoyancy * 4.0F)) // 0x6C27CA (FCOMPP + JNE: a NaN takes the early return)
        return true;

    // 0x6C27D5: `0.0 > x ? 0.0 : x` (a NaN stays a NaN)
    float fBuoyancy = fCurrentBuoyancy - fMoveForceZ;
    if (0.0F > fBuoyancy)
        fBuoyancy = 0.0F;
    vecBuoyancyForce->z = fBuoyancy;
    return true;
}

// 0x6C2B90
void cBuoyancy::PreCalcSetup(CPhysical* entity, float fBuoyancy)
{
    CVehicle* vehicle = entity->AsVehicle();
    m_bProcessingBoat = entity->GetIsTypeVehicle() && vehicle->IsBoat();
    auto cm = entity->GetColModel();
    m_vecBoundingMin = cm->m_boundBox.m_vecMin;
    m_vecBoundingMax = cm->m_boundBox.m_vecMax;

    if (!m_bProcessingBoat) {
        switch (entity->GetModelIndex()) {
        case MODEL_LEVIATHN: //417
            m_vecBoundingMin.y *= 0.4F;
            m_vecBoundingMax.y *= 1.15F;
            break;
        case MODEL_SKIMMER: //460
            m_vecBoundingMin.x *= 0.3F;
            m_vecBoundingMin.y = m_vecBoundingMax.y * -0.6F;
            m_vecBoundingMin.z -= 0.1F;
            m_vecBoundingMax.x *= 0.3F;
            m_vecBoundingMax.y *= 1.4F;
            break;
        default:
            if (entity->GetIsTypeVehicle() && vehicle->IsSubHeli()) {
                m_vecBoundingMin.y = -m_vecBoundingMax.y;
                m_vecBoundingMax.z = m_vecBoundingMin.z * -1.1F;
                m_vecBoundingMin.z *= 0.85F;
            }
            break;
        }
    }
    else {
        switch (entity->GetModelIndex()) {
        case MODEL_SQUALO: //446
            m_vecBoundingMax.y *= 0.9F;
            m_vecBoundingMin.y *= 0.9F;
            break;
        case MODEL_SPEEDER: //452
            m_vecBoundingMax.y *= 1.25F;
            m_vecBoundingMin.y *= 0.83F;
            break;
        case MODEL_REEFER: //453
        case MODEL_JETMAX: //498
            m_vecBoundingMin.y *= 0.9F;
            break;
        case MODEL_TROPIC: //454
            m_vecBoundingMax.y *= 1.3F;
            m_vecBoundingMin.y *= 0.82F;
            m_vecBoundingMin.z -= 0.2F;
            break;
        case MODEL_COASTG: //472
            m_vecBoundingMax.y *= 1.1F;
            m_vecBoundingMin.y *= 0.9F;
            m_vecBoundingMin.z -= 0.3F;
            break;
        case MODEL_DINGHY: //473
            m_vecBoundingMax.y *= 1.3F;
            m_vecBoundingMin.y *= 0.9F;
            m_vecBoundingMin.z -= 0.2F;
            break;
        case MODEL_MARQUIS: //484
            m_vecBoundingMax.y *= 1.1F;
            m_vecBoundingMin.y *= 0.9F;
            break;
        case MODEL_LAUNCH: //595
            m_vecBoundingMax.y *= 1.25F;
            m_vecBoundingMin.y *= 0.8F;
            m_vecBoundingMin.z -= 0.1F;
            break;
        default:
            m_vecBoundingMax.y *= 1.05F;
            m_vecBoundingMin.y *= 0.9F;
            break;
        }
    }

    // Calculate center offset and "normalized" version of it
    // (it's not normalized vector, just the offset scaled by multiplicative inverse of it's longest component
    //  so the longest component is equal to 1.0F)
    // 0x6C2DE1: (max - min) * 0.5 per component; the longest one (first of z, y, x that is strictly greater than the others) becomes exactly 1.0, the others are
    // multiplied by the reciprocal that stays on the x87 stack
    m_vecCenterOffset.x = (m_vecBoundingMax.x - m_vecBoundingMin.x) * 0.5F;
    m_vecCenterOffset.y = (m_vecBoundingMax.y - m_vecBoundingMin.y) * 0.5F;
    m_vecCenterOffset.z = (m_vecBoundingMax.z - m_vecBoundingMin.z) * 0.5F;
    if (m_vecCenterOffset.z > m_vecCenterOffset.x && m_vecCenterOffset.z > m_vecCenterOffset.y) {
        const x87d recip = (x87d)1.0 / (x87d)m_vecCenterOffset.z;
        m_vecNormalizedCenterOffset.z = 1.0F;
        m_vecNormalizedCenterOffset.x = (float)((x87d)m_vecCenterOffset.x * recip);
        m_vecNormalizedCenterOffset.y = (float)((x87d)m_vecCenterOffset.y * recip);
    } else if (m_vecCenterOffset.y > m_vecCenterOffset.x && m_vecCenterOffset.y > m_vecCenterOffset.z) {
        const x87d recip = (x87d)1.0 / (x87d)m_vecCenterOffset.y;
        m_vecNormalizedCenterOffset.y = 1.0F;
        m_vecNormalizedCenterOffset.x = (float)((x87d)m_vecCenterOffset.x * recip);
        m_vecNormalizedCenterOffset.z = (float)(recip * (x87d)m_vecCenterOffset.z);
    } else {
        const x87d recip = (x87d)1.0 / (x87d)m_vecCenterOffset.x;
        m_vecNormalizedCenterOffset.x = 1.0F;
        m_vecNormalizedCenterOffset.y = (float)(recip * (x87d)m_vecCenterOffset.y);
        m_vecNormalizedCenterOffset.z = (float)(recip * (x87d)m_vecCenterOffset.z);
    }
    m_fNumCheckedPoints = 1.0F;
    m_vecTurnPoint.Set(0.0F, 0.0F, 0.0F);
    m_bInWater = false;
    m_fEntityWaterImmersion = 0.0F;
    m_vecPos = entity->GetPosition();
    m_fWaterLevel += m_fUnkn2;
    m_vecInitialZPos.Set(0.0F, 0.0F, m_vecPos.z);
    m_fBuoyancy = fBuoyancy;
}

// 0x6C34E0
void cBuoyancy::AddSplashParticles(CPhysical* entity, CVector vecFrom, CVector vecTo, CVector vecSplashDir, uint8 bReduceParticleSize)
{
    // 0x6C3500: the exe sums the squares in z, y, x order, every step rounded to float (PC24)
    const auto Mag = [](float x, float y, float z) { return sqrtf(z * z + y * y + x * x); };
    const CVector vecDelta = vecTo - vecFrom;
    auto fDistBetweenPoints = Mag(vecDelta.x, vecDelta.y, vecDelta.z);
    auto vecUsedSpeed = entity->m_vecMoveSpeed;
    auto fMoveSpeed = Mag(vecUsedSpeed.x, vecUsedSpeed.y, vecUsedSpeed.z);
    if (fMoveSpeed > 0.1F) {
        // 0x6C358B: every component is multiplied by 1/speed and then by 0.1 (two roundings), not by (1/speed * 0.1)
        const float fMult = 1.0F / fMoveSpeed;
        vecUsedSpeed.x = (vecUsedSpeed.x * fMult) * 0.1F;
        vecUsedSpeed.y = (vecUsedSpeed.y * fMult) * 0.1F;
        vecUsedSpeed.z = (vecUsedSpeed.z * fMult) * 0.1F;
        fMoveSpeed = 0.1F;
    }

    if (!(fMoveSpeed > 0.05F)) // 0x6C35F5: NaN returns too
        return;

    FxPrtMult_c curParticle(1.0F, 1.0F, 1.0F, 0.1F, 0.5F, 1.0F, 0.2F);
    if (bReduceParticleSize) {
        curParticle.m_fSize *= 0.5F;
        curParticle.m_fLife *= 0.5F;
    }

    // 0x6C3680: x = (speed.x * 0) * 120, y = (speed.y * 0) * 120, z = (speed.z * -1) * 120 (components of the clamped speed vector; the first review wrongly shifted them / used the scalar speed)
    const CVector vecVelocityModifier{ (vecUsedSpeed.x * 0.0F) * 120.0F, (vecUsedSpeed.y * 0.0F) * 120.0F, (vecUsedSpeed.z * -1.0F) * 120.0F };
    // 0x6C36CA: the exe adds a second term, the entity's unclamped move speed * 0 * 0 (zero apart from sign/NaN), after the modifier
    const CVector vecZeroTerm{ entity->m_vecMoveSpeed.x * 0.0F, entity->m_vecMoveSpeed.y * 0.0F, (entity->m_vecMoveSpeed.z * 0.0F) * 0.0F };

    auto iNumParticles = std::max(1, NOTSA_FTOL(int32, fDistBetweenPoints + fDistBetweenPoints));
    for (int32 iIter = 0; iIter < iNumParticles; ++iIter) {
        auto fCurrentProgress = static_cast<float>(iIter) / static_cast<float>(iNumParticles);
        // 0x6C3739: from + (to - from) * progress, not the (1 - t) * from + t * to form of Lerp
        const CVector vecCurPoint = vecFrom + vecDelta * fCurrentProgress;
        auto vecTransformedPoint = entity->m_matrix->TransformPoint(vecCurPoint);

        if (!entity->GetIsTypePed()) {
            const auto& vecEntPos = entity->GetPosition();
            vecSplashDir = vecTransformedPoint - vecEntPos;
        }
        vecSplashDir.z = 0.0F;
        vecSplashDir.Normalise();

        float fRand = CGeneral::GetRandomNumberInRange(0.0F, 0.5F);
        vecTransformedPoint += (vecSplashDir * fRand);
        g_fx.m_WaterSplash->AddParticle(vecTransformedPoint, vecSplashDir * fMoveSpeed * 60.0F + vecVelocityModifier + vecZeroTerm, 0.0F, curParticle);
    }

    if (entity->GetIsTypePed()) {
        auto ped = entity->AsPed();
        auto swimTask = ped->GetIntelligence()->GetTaskSwim();
        if (!swimTask) {
            auto vecPedForward = entity->GetForwardVector();
            auto fPedAngle = CGeneral::GetAngleBetweenPoints(vecPedForward.x, vecPedForward.y, 0.0F, 0.0F);
            fPedAngle = CGeneral::LimitAngle(fPedAngle) + 180.0F;

            curParticle = FxPrtMult_c(1.0F, 1.0F, 1.0F, 0.2F, 0.4F, 0.0F, 0.5F);
            auto vecPedParticlePos = entity->GetPosition() + (vecPedForward * 0.4F);

            if (ped->GetPlayerData())
                vecPedParticlePos.z = ped->GetPlayerData()->m_fWaterHeight;
            else
                vecPedParticlePos.z += 0.5F;

            g_fx.m_Wake->AddParticle(vecPedParticlePos, {}, 0.0F, curParticle, fPedAngle);
            ped->GetAE().AddAudioEvent(eAudioEvents::AE_PED_SWIM_WAKE);
        }
    }

    AudioEngine.ReportWaterSplash(entity, -100.0F, false);
}

void cBuoyancy::SimpleCalcBuoyancy(CPhysical* entity)
{
    CVector vecAllPoints[3][3];

    // 0x6C3B30: the exe ACCUMULATES the sample coordinates (x += offset.x per outer step, y += offset.y per inner step), it does not multiply
    float fCurX = m_vecBoundingMin.x;
    for (int32 iXMult = 0; iXMult < 3; ++iXMult, fCurX = fCurX + m_vecCenterOffset.x) {
        float fCurY = m_vecBoundingMin.y;
        for (int32 iYMult = 0; iYMult < 3; ++iYMult, fCurY = fCurY + m_vecCenterOffset.y) {
            auto& pCurVec = vecAllPoints[iXMult][iYMult];
            pCurVec.Set(0.0F, 0.0F, 0.0F);

            auto vecCurPoint = CVector();
            vecCurPoint.x = fCurX;
            vecCurPoint.y = fCurY;
            vecCurPoint.z = 0.0F;
            tWaterLevel eState;
            FindWaterLevel(m_vecInitialZPos, &vecCurPoint, &eState);
            cBuoyancy::fPointVolMultiplier = 1.0F;

            if (eState == tWaterLevel::COMPLETELY_ABOVE_WATER)
                pCurVec.z = m_vecBoundingMin.z;
            else {
                SimpleSumBuoyancyData(&vecCurPoint, eState);
                pCurVec = vecCurPoint;
            }
        }
    }

    auto fHeight = m_vecBoundingMax.z - m_vecBoundingMin.z;
    m_fEntityWaterImmersion = m_fEntityWaterImmersion / (9.0F * fHeight);
    auto fHalfHeightZ = m_vecBoundingMin.z + fHeight * 0.5F;

    for (int32 i = 0; i < 2; ++i) {
        auto fMinYHeight = vecAllPoints[i][0].z;            // 000      000     ^y
        auto fMinYHeight2 = vecAllPoints[i + 1][0].z;       // 000  ->  000     │   x
        if (fMinYHeight > fHalfHeightZ                      // xx0      0xx     └───>
            && fMinYHeight < m_vecBoundingMax.z
            && fMinYHeight2 > fHalfHeightZ
            && fMinYHeight2 < m_vecBoundingMax.z) {

            CVector vecDir(0.0F, -1.0F, 0.0F);
            AddSplashParticles(entity, vecAllPoints[i][0], vecAllPoints[i + 1][0], vecDir, false);
        }

        auto fMaxYHeight = vecAllPoints[i][2].z;            // xx0      0xx     ^y
        auto fMaxYHeight2 = vecAllPoints[i + 1][2].z;       // 000  ->  000     │   x
        if (fMaxYHeight > fHalfHeightZ                      // 000      000     └───>
            && fMaxYHeight < m_vecBoundingMax.z
            && fMaxYHeight2 > fHalfHeightZ
            && fMaxYHeight2 < m_vecBoundingMax.z) {

            CVector vecDir(0.0F, 1.0F, 0.0F);
            AddSplashParticles(entity, vecAllPoints[i][2], vecAllPoints[i + 1][2], vecDir, false);
        }
    }

    for (int32 i = 0; i < 2; ++i) {
        auto fMinXHeight = vecAllPoints[0][i].z;            // 000      x00     ^y
        auto fMinXHeight2 = vecAllPoints[0][i + 1].z;       // x00  ->  x00     │   x
        if (fMinXHeight > fHalfHeightZ                      // x00      000     └───>
            && fMinXHeight < m_vecBoundingMax.z
            && fMinXHeight2 > fHalfHeightZ
            && fMinXHeight2 < m_vecBoundingMax.z) {

            CVector vecDir(-1.0F, 0.0F, 0.0F);
            AddSplashParticles(entity, vecAllPoints[0][i], vecAllPoints[0][i + 1], vecDir, false);
        }

        auto fMaxXHeight = vecAllPoints[2][i].z;            // 000      00x     ^y
        auto fMaxXHeight2 = vecAllPoints[2][i + 1].z;       // 00x  ->  00x     │   x
        if (fMaxXHeight > fHalfHeightZ                      // 00x      000     └───>
            && fMaxXHeight < m_vecBoundingMax.z
            && fMaxXHeight2 > fHalfHeightZ
            && fMaxXHeight2 < m_vecBoundingMax.z) {

            CVector vecDir(1.0F, 0.0F, 0.0F);
            AddSplashParticles(entity, vecAllPoints[2][i], vecAllPoints[2][i + 1], vecDir, false); // BUG: used [i][2] / [i + 1][2] (the max Y row) here
        }
    }
}

float cBuoyancy::SimpleSumBuoyancyData(CVector* vecWaterOffset, tWaterLevel ePointState)
{
    if (!cBuoyancy::calcStruct.bBuoyancyDataSummed)
        cBuoyancy::calcStruct.bBuoyancyDataSummed = true;

    auto fPointDistanceToWaterSurface = fabs(vecWaterOffset->z - m_vecBoundingMin.z) - (1.0F - cBuoyancy::fPointVolMultiplier);
    cBuoyancy::calcStruct.fAddedDistToWaterSurface = fPointDistanceToWaterSurface;
    if (fPointDistanceToWaterSurface < 0.0F)
        return 0.0F;

    if (m_bProcessingBoat)
        cBuoyancy::calcStruct.fAddedDistToWaterSurface = pow(cBuoyancy::calcStruct.fAddedDistToWaterSurface * cBuoyancy::fPointVolMultiplier, 2.0F);

    m_fEntityWaterImmersion += cBuoyancy::calcStruct.fAddedDistToWaterSurface;

    cBuoyancy::calcStruct.vecCurOffsetTurnPoint.x = vecWaterOffset->x * m_vecNormalizedCenterOffset.x;
    cBuoyancy::calcStruct.vecCurOffsetTurnPoint.y = vecWaterOffset->y * m_vecNormalizedCenterOffset.y;
    cBuoyancy::calcStruct.vecCurOffsetTurnPoint.z = (vecWaterOffset->z + m_vecBoundingMin.z) * m_vecNormalizedCenterOffset.z * 0.5F;

    if (m_bFlipUnknVector)
        cBuoyancy::calcStruct.vecCurOffsetTurnPoint *= -1.0F;

    // Rolling average calculation, averages the move force from all checked points
    cBuoyancy::calcStruct.fNewPointContribution = 1.0F / m_fNumCheckedPoints;
    cBuoyancy::calcStruct.fCurrentAverageContribution = 1.0F - cBuoyancy::calcStruct.fNewPointContribution;
    auto vecNewPointContribution = cBuoyancy::calcStruct.vecCurOffsetTurnPoint * cBuoyancy::calcStruct.fNewPointContribution * cBuoyancy::calcStruct.fAddedDistToWaterSurface;
    auto vecCurrentAverageContibution = m_vecTurnPoint * cBuoyancy::calcStruct.fCurrentAverageContribution;
    m_vecTurnPoint = vecNewPointContribution + vecCurrentAverageContibution;

    m_fNumCheckedPoints += 1.0F;
    m_bInWater = true;

    return cBuoyancy::calcStruct.fAddedDistToWaterSurface;
}

void cBuoyancy::FindWaterLevel(const CVector& vecInitialZPos, CVector* outVecOffset, tWaterLevel* outInWaterState)
{
    CVector transformedPos = m_EntityMatrix.TransformVector(*outVecOffset);
    auto vecWorldPos = transformedPos + m_vecPos;
    CWaterLevel::GetWaterLevel(vecWorldPos.x, vecWorldPos.y, m_vecPos.z, outVecOffset->z, true, nullptr);
    outVecOffset->z -= (transformedPos.z + vecInitialZPos.z);

    if (outVecOffset->z > m_vecBoundingMax.z) {
        outVecOffset->z = m_vecBoundingMax.z;
        *outInWaterState = tWaterLevel::COMPLETELY_UNDER_WATER;
    }
    else if (outVecOffset->z < m_vecBoundingMin.z) {
        outVecOffset->z = m_vecBoundingMin.z;
        *outInWaterState = tWaterLevel::COMPLETELY_ABOVE_WATER;
    }
    else {
        *outInWaterState = tWaterLevel::COLLIDING_WITH_WATER;
    }
}

void cBuoyancy::FindWaterLevelNorm(const CVector& vecInitialZPos, CVector* outVecOffset, tWaterLevel* outInWaterState, CVector* outVecNormal)
{
#ifdef NOTSA_STATEHASH
    const notsa::rr::Wave54Scope wave54; // BOOTLOG54 (log only): marks the GetWaterLevel calls of FindWaterLevelNorm
#endif
    CVector transformedPos = m_EntityMatrix.TransformVector(*outVecOffset);
    auto vecWorldPos = transformedPos + m_vecPos;
    CWaterLevel::GetWaterLevel(vecWorldPos.x, vecWorldPos.y, m_vecPos.z, outVecOffset->z, true, outVecNormal);
    outVecOffset->z -= (transformedPos.z + vecInitialZPos.z);

    if (outVecOffset->z > m_vecBoundingMax.z) {
        outVecOffset->z = m_vecBoundingMax.z;
        *outInWaterState = tWaterLevel::COMPLETELY_UNDER_WATER;
    }
    else if (outVecOffset->z < m_vecBoundingMin.z) {
        outVecOffset->z = m_vecBoundingMin.z;
        *outInWaterState = tWaterLevel::COMPLETELY_ABOVE_WATER;
    }
    else {
        *outInWaterState = tWaterLevel::COLLIDING_WITH_WATER;
    }
}
