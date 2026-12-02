--- Optional: put this script's class in a module (namespace). Without it the
--- class is imported as "meteor.game.PlayerController".
--- MODULE "game.mymodule"
---
--- Third-person character controller for a Dynamic capsule.
---   * Grounding from collision normals (needs "Collision Events" on the body).
---   * Acceleration / deceleration, reduced air control.
---   * Coyote time, jump buffering, variable jump height (release Space early).
---   * Faster falling and a terminal fall speed.
---   * Moves along slopes instead of bouncing down them.
--- Tip: set the body's Friction to 0 - velocity is driven here every step.

local ThirdPersonCameraController = import("meteor.game.ThirdPersonCameraController")

local PlayerController = CLASS("PlayerController", Behaviour) {
    -- Nodes
    bodyNodePath = "",
    rootNodePath = "./Root",
    animationNodePath = "./characterMedium",
    cameraNodePath = "./MainCamera",
    noiseMakerPath = "./NoiseMaker",

    -- Health
    maxHealth = 100,

    -- Movement
    moveSpeed = 5,
    sprintMoveSpeed = 8,
    groundAcceleration = 60,     -- m/s² towards the target speed on the ground
    groundDeceleration = 80,     -- m/s² when no input on the ground
    airControl = 0.35,           -- fraction of ground acceleration while steering in the air
    airDeceleration = 1,         -- m/s² of drag in the air with no input (0 = keep all momentum)
    maxSlopeAngle = 45,          -- steeper contacts are walls, not ground
    directionLerpSpeed = 12,

    -- Jumping
    jumpVelocity = 5,
    coyoteTime = 0.12,           -- seconds you can still jump after walking off a ledge
    jumpBufferTime = 0.12,       -- seconds a jump press is remembered before landing
    jumpCutMultiplier = 0.5,     -- upward speed kept when Space is released early
    extraFallGravity = 12,       -- extra m/s² while falling, for a snappier arc
    maxFallSpeed = 30,

    -- Animation
    idleClip = "Root|Idle",
    runClip = "Root|Run",
    jumpClip = "Root|Jump",
    deathClip = "Death_A",
    animationBlendTime = 0.15,
    sprintAnimationSpeed = 2,
    runAnimationThreshold = 0.1,  -- horizontal speed that switches idle -> run

    -- State
    _body = nil,
    _root = nil,
    _animation = nil,
    _camera = nil,
    _cameraController = nil,
    _noiseMaker = nil,
    _rootBaseRotation = nil,
    _rootBaseForward = nil,
    _facingYaw = 0,               -- degrees from the root's starting forward
    _moveDirection = nil,
    _isSprinting = false,
    _jumpHeld = false,

    _groundContacts = nil,        -- { { entity = e, normal = n } }
    _groundNormal = nil,
    _isGrounded = false,
    _timeSinceGrounded = 0,
    _jumpBufferTimer = 0,
    _isJumping = false,           -- rising from our own jump (cut on release)
    _jumpCooldown = 0,            -- ignore ground contacts right after take-off

    _currentAnimation = nil,
    _health = 0,
    _isDead = false,

    -- ------------------------------------------------------------------------
    -- Lifecycle
    -- ------------------------------------------------------------------------

    onStart = function(self)
        self._health = self.maxHealth
        self._moveDirection = SVector3.zero()
        self._groundNormal = SVector3.up()
        self._groundContacts = {}
        self._timeSinceGrounded = math.huge

        local entity = self:myEntity()
        self:findRoot(entity)
        self:findNoiseMaker(entity)
        self:findCamera()
        self:findBody(entity)
        self:findAnimation(entity)
    end,

    onTick = function(self, dt)
        if self._isDead then
            return
        end

        self:readInput()
        self:updateFacing(dt)
        self:updateAnimation()
    end,

    onFixedTick = function(self, fdt)
        if self._body == nil then
            return
        end

        local velocity = self._body:getLinearVelocity()

        if self._isDead then
            -- Stop walking but keep falling, so a mid-air death lands.
            self._body:setLinearVelocity(SVector3.new(0, velocity.y, 0))
            self._body:setAngularVelocity(SVector3.zero())
            return
        end

        self:updateGrounded(velocity, fdt)

        local vertical = velocity.y
        vertical = self:applyJump(vertical, fdt)
        vertical = self:applyFallGravity(vertical, fdt)

        local horizontal = self:computeHorizontalVelocity(velocity, fdt)

        local newVelocity
        if self._isGrounded and not self._isJumping then
            -- Follow the slope: keeps the capsule on ramps instead of
            -- hopping down them or losing speed going up.
            newVelocity = horizontal:projectOnPlane(self._groundNormal)
        else
            newVelocity = SVector3.new(horizontal.x, vertical, horizontal.z)
        end

        self._body:setLinearVelocity(newVelocity)
        self._body:setAngularVelocity(SVector3.zero())
    end,

    onStop = function(self)
        if self._body ~= nil and self._body:isValidBody() then
            self._body:setAngularVelocity(SVector3.zero())
        end
        self._root = nil
        self._camera = nil
        self._cameraController = nil
        self._isSprinting = false
        self._groundContacts = {}
    end,

    -- ------------------------------------------------------------------------
    -- Ground detection (collision messages - "Collision Events" must be on)
    -- ------------------------------------------------------------------------

    onCollisionEnter = function(self, data)
        self:recordContact(data)
    end,

    onCollisionStay = function(self, data)
        self:recordContact(data)
    end,

    onCollisionExit = function(self, data)
        self:removeContact(data.otherEntity)
    end,

    recordContact = function(self, data)
        if self._groundContacts == nil or data.otherEntity == nil then
            return
        end
        -- contactNormal points from the other body towards us: ground is "up".
        local minUp = math.cos(math.rad(self.maxSlopeAngle))
        local isGround = data.contactNormal.y >= minUp

        for i, contact in ipairs(self._groundContacts) do
            if contact.entity == data.otherEntity then
                if isGround then
                    contact.normal = data.contactNormal
                else
                    table.remove(self._groundContacts, i)   -- now touching it as a wall
                end
                return
            end
        end
        if isGround then
            table.insert(self._groundContacts, { entity = data.otherEntity, normal = data.contactNormal })
        end
    end,

    removeContact = function(self, otherEntity)
        if self._groundContacts == nil then
            return
        end
        for i, contact in ipairs(self._groundContacts) do
            if contact.entity == otherEntity then
                table.remove(self._groundContacts, i)
                return
            end
        end
    end,

    updateGrounded = function(self, velocity, fdt)
        self._jumpCooldown = math.max(self._jumpCooldown - fdt, 0)

        -- A destroyed ground object never sends Exit with a usable entity:
        -- falling fast means we're not on anything.
        if velocity.y < -2 then
            self._groundContacts = {}
        end

        local grounded = #self._groundContacts > 0 and self._jumpCooldown <= 0

        -- A body at rest falls asleep and stops reporting contacts (older engine
        -- builds even send onCollisionExit for it). Grounded last step and
        -- perfectly still now means we're asleep on the ground, not airborne.
        if not grounded and self._isGrounded and self._jumpCooldown <= 0
            and velocity:lengthSquared() < 0.000001 then
            grounded = true
        end
        if grounded then
            -- Average the ground normals (standing on a seam between two objects).
            local sum = SVector3.zero()
            for _, contact in ipairs(self._groundContacts) do
                sum = sum + contact.normal
            end
            self._groundNormal = sum:lengthSquared() > 0 and sum:normalized() or SVector3.up()
            self._timeSinceGrounded = 0
            if velocity.y <= 0.01 then
                self._isJumping = false   -- landed
            end
        else
            self._groundNormal = SVector3.up()
            self._timeSinceGrounded = self._timeSinceGrounded + fdt
        end
        self._isGrounded = grounded
    end,

    -- ------------------------------------------------------------------------
    -- Movement
    -- ------------------------------------------------------------------------

    readInput = function(self)
        local x, z = 0, 0
        if not SInput.isUIConsumingKeyboard() then
            if SInput.isDown(EKeyCode.D) or SInput.isDown(EKeyCode.Right) then x = x + 1 end
            if SInput.isDown(EKeyCode.A) or SInput.isDown(EKeyCode.Left)  then x = x - 1 end
            if SInput.isDown(EKeyCode.S) or SInput.isDown(EKeyCode.Down)  then z = z - 1 end
            if SInput.isDown(EKeyCode.W) or SInput.isDown(EKeyCode.Up)    then z = z + 1 end

            if SInput.pressedThisFrame(EKeyCode.Space) then
                self._jumpBufferTimer = self.jumpBufferTime
            end
            self._jumpHeld = SInput.isDown(EKeyCode.Space)
        else
            self._jumpHeld = false
        end

        local forward, right = self:getCameraAxes()
        local direction = right * x + forward * z
        if direction:lengthSquared() > 1 then
            direction = direction:normalized()
        end
        self._moveDirection = direction
        self._isSprinting = SInput.isShiftDown() and direction:lengthSquared() > 0
    end,

    getCameraAxes = function(self)
        local forward = SVector3.new(0, 0, 1)
        local right = SVector3.new(-1, 0, 0)
        if self._camera ~= nil then
            local f = self._camera:getForwardVector()
            local r = self._camera:getRightVector()
            f = SVector3.new(f.x, 0, f.z)
            r = SVector3.new(r.x, 0, r.z)
            if f:lengthSquared() > 0 then forward = f:normalized() end
            if r:lengthSquared() > 0 then right = r:normalized() end
        end
        return forward, right
    end,

    computeHorizontalVelocity = function(self, velocity, fdt)
        local speed = self._isSprinting and self.sprintMoveSpeed or self.moveSpeed
        local target = self._moveDirection * speed
        local current = SVector3.new(velocity.x, 0, velocity.z)

        local hasInput = self._moveDirection:lengthSquared() > 0
        local rate
        if self._isGrounded then
            rate = hasInput and self.groundAcceleration or self.groundDeceleration
        elseif hasInput then
            -- Steering in the air: reduced, but still towards the input.
            rate = self.groundAcceleration * self.airControl
        else
            -- No input in the air: keep the jump's momentum (light drag only).
            rate = self.airDeceleration
        end
        return SVector3.moveTowards(current, target, rate * fdt)
    end,

    applyJump = function(self, vertical, fdt)
        self._jumpBufferTimer = math.max(self._jumpBufferTimer - fdt, 0)

        local canJump = self._timeSinceGrounded <= self.coyoteTime and not self._isJumping
        if self._jumpBufferTimer > 0 and canJump then
            self._jumpBufferTimer = 0
            self._isJumping = true
            self._isGrounded = false
            self._timeSinceGrounded = math.huge   -- no second coyote jump
            self._jumpCooldown = 0.1              -- the floor contact lingers a step
            self._groundContacts = {}
            return self.jumpVelocity
        end

        -- Released early while rising: cut the jump short (once).
        if self._isJumping and not self._jumpHeld and vertical > 0 then
            self._isJumping = false
            return vertical * self.jumpCutMultiplier
        end
        return vertical
    end,

    applyFallGravity = function(self, vertical, fdt)
        if self._isGrounded or vertical >= 0 then
            return vertical
        end
        return math.max(vertical - self.extraFallGravity * fdt, -self.maxFallSpeed)
    end,

    updateFacing = function(self, dt)
        if self._root == nil or self._rootBaseRotation == nil or self._rootBaseForward == nil then
            return
        end
        if self._moveDirection:lengthSquared() <= 0 then
            return
        end

        -- Blend the yaw angle (degrees) along the shortest arc. Blending the
        -- direction vector instead stalls on a 180° turn: halfway between
        -- forward and back is zero length, so it keeps pointing the old way.
        local targetYaw = SVector3.signedAngle(self._rootBaseForward, self._moveDirection, SVector3.up())
        local delta = (targetYaw - self._facingYaw + 180) % 360 - 180
        local alpha = 1 - math.exp(-self.directionLerpSpeed * dt)
        self._facingYaw = self._facingYaw + delta * alpha

        self._root:setWorldRotation(eulerToQuaternion(0, self._facingYaw, 0) * self._rootBaseRotation)
    end,

    -- ------------------------------------------------------------------------
    -- Animation
    -- ------------------------------------------------------------------------

    updateAnimation = function(self)
        if self._animation == nil then
            return
        end

        local velocity = self._body ~= nil and self._body:getLinearVelocity() or SVector3.zero()
        local horizontalSpeed = SVector3.new(velocity.x, 0, velocity.z):length()

        local clip = self.idleClip
        if not self._isGrounded then
            clip = self.jumpClip
        elseif horizontalSpeed > self.runAnimationThreshold then
            clip = self.runClip
        end

        -- Run animation speed follows actual speed, so acceleration looks right.
        local animationSpeed = 1
        if clip == self.runClip then
            animationSpeed = math.max(horizontalSpeed / self.moveSpeed, 0.5)
            animationSpeed = math.min(animationSpeed, self.sprintAnimationSpeed)
        end
        if math.abs(self._animation:getSpeed() - animationSpeed) > 0.01 then
            self._animation:setSpeed(animationSpeed)
        end

        self:playAnimation(clip, true)
    end,

    playAnimation = function(self, clip, loop)
        if clip == self._currentAnimation then
            return
        end
        self._currentAnimation = clip
        if not self._animation:hasClip(clip) then
            MLogger.warn("PlayerController: animation clip not found: '" .. clip .. "'")
            return
        end
        if not self._animation:playClip(clip, self.animationBlendTime, loop) then
            MLogger.warn("PlayerController: failed to play animation clip '" .. clip .. "'")
        end
    end,

    -- ------------------------------------------------------------------------
    -- Health
    -- ------------------------------------------------------------------------

    isGrounded = function(self)
        return self._isGrounded
    end,

    getHealthPerc = function(self)
        return self._health / self.maxHealth
    end,

    applyDamage = function(self, amount)
        if self._isDead or amount <= 0 then
            return
        end

        self._health = math.max(self._health - amount, 0)
        if self._noiseMaker ~= nil then
            self._noiseMaker:play()
        end
        if self._cameraController ~= nil then
            self._cameraController:shake()
        end
        MLogger.info("PlayerController: health is now " .. self._health .. "/" .. self.maxHealth)
        if self._health <= 0 then
            self:die()
        end
    end,

    die = function(self)
        if self._isDead then
            return
        end

        self._isDead = true
        self._moveDirection = SVector3.zero()
        self._isSprinting = false
        self._jumpBufferTimer = 0
        if self._animation ~= nil then
            self._animation:setSpeed(1)
            self:playAnimation(self.deathClip, false)
        end
        MLogger.info("PlayerController: player died")
    end,

    -- ------------------------------------------------------------------------
    -- Setup helpers
    -- ------------------------------------------------------------------------

    findRoot = function(self, entity)
        self._root = entity:find(self.rootNodePath)
        if self._root == nil then
            MLogger.error("PlayerController: root node not found at '" .. self.rootNodePath .. "'")
            return
        end
        self._rootBaseRotation = self._root:getWorldRotation()
        local rootForward = self._root:getForwardVector()
        rootForward = SVector3.new(rootForward.x, 0, rootForward.z)
        if rootForward:lengthSquared() > 0 then
            self._rootBaseForward = rootForward:normalized()
        end
        self._facingYaw = 0
    end,

    findNoiseMaker = function(self, entity)
        local noiseMakerEntity = entity:find(self.noiseMakerPath)
        if noiseMakerEntity == nil then
            MLogger.warn("PlayerController: noise maker not found at '" .. self.noiseMakerPath .. "'")
            return
        end
        self._noiseMaker = MAudioSource(noiseMakerEntity)
        if self._noiseMaker == nil then
            MLogger.warn("PlayerController: failed to get noise maker audio source")
        end
    end,

    findCamera = function(self)
        local sceneManager = MSceneManager.getSceneManagerInstance()
        local scene = sceneManager ~= nil and sceneManager:getActiveScene() or nil
        if scene ~= nil then
            self._camera = scene:find(self.cameraNodePath)
        end
        if self._camera == nil then
            MLogger.error("PlayerController: camera not found at path '" .. self.cameraNodePath .. "'")
            return
        end
        self._cameraController = ThirdPersonCameraController(self._camera:getScript())
        if self._cameraController == nil then
            MLogger.warn("PlayerController: MainCamera has no ThirdPersonCameraController script")
        end
    end,

    findBody = function(self, entity)
        local bodyEntity = entity
        if self.bodyNodePath ~= "" then
            bodyEntity = entity:find(self.bodyNodePath)
        end
        if bodyEntity ~= nil then
            local body = MCollisionBodyEntity(bodyEntity)
            if body ~= nil and body:isValidBody() then
                self._body = body
                -- Upright capsule: only yaw may rotate. Saved with the body
                -- (Freeze Rotation in the inspector), so this just enforces it.
                self._body:setRotationConstraints(false, true, false)
                self._body:setAngularVelocity(SVector3.zero())
                if not self._body.receiveCollisionEvents then
                    MLogger.warn("PlayerController: turn on 'Collision Events' on the body - ground detection needs them")
                end
            end
        end
        if self._body == nil then
            MLogger.error("PlayerController: no valid collision body found at bodyNodePath '" .. self.bodyNodePath .. "'")
        end
    end,

    findAnimation = function(self, entity)
        local animationEntity = entity
        if self.animationNodePath ~= "" then
            animationEntity = entity:find(self.animationNodePath)
        end
        if animationEntity ~= nil then
            self._animation = MSkeletalMeshEntity(animationEntity)
        end
        if self._animation == nil then
            MLogger.error("PlayerController: skeletal mesh not found at animationNodePath '" .. self.animationNodePath .. "'")
        end
    end,
}

return PlayerController
