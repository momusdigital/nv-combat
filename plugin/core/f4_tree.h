// Fallout 4's combat behaviour runner (CombatBehaviorThread, CombatBehaviorController, CombatBehaviorResource and the control nodes;
// 1.10.163), ported function by function from the decomp. Pure code: no game, no globals. Addresses are Fallout 4's.
// The trees are tables (f4_trees.h, generated from the game's own); what a leaf does and what a condition reads is the Host's.
// Proof: v2/proof/prove_tree.py runs Fallout 4's own runner and this one on the same made-up trees and compares the traces.
#pragma once
#include <algorithm>
#include <cfloat>
#include <vector>

namespace f4
{
enum Kind : unsigned char
{
    kRoot, kLink, kIf, kSequence, kLoop, kRepeat, kFallback, kFallbackRandom, kLoopFallback, kImmediateFallback, kSelectFirstTrue,
    kSelectIndex, kSelectValue, kSelectRandomChance, kSelectRandomChoice, kDynamicSelect, kDynamicIf, kParallel, kSpawnParallel,
    kWaitEvent, kWaitFor, kAcquire, kChangePriority, kResetResource, kIdle, kForceFail, kForceSuccess, kIgnoreFailure, kDo, kEval,
    kEvalEach, kContext, kLeaf
};
struct Node
{
    unsigned char kind;
    unsigned char flags;    // kIf: 1 = false fails; kAcquire: 1 interrupt, 2 only on top, 4 no second try; kRepeat: 1 after success, 2 after failure; kSpawnParallel: 1 wait for all
    short parent, kid, next;  // first child, next sibling (-1: none)
    short value;            // an expression: what a selector above reads, or the condition the node itself waits on (-1: none)
    short expr, expr2;      // kIf, kDo, kEval: the expression; kIdle, kSpawnParallel: the number (-1: `num`); kLeaf: its arguments
    short what;             // kLink: the tree's root node; kAcquire, kChangePriority, kResetResource: which lock; kWaitEvent, kContext, kLeaf: which
    float num;              // a fixed number; kAcquire, kChangePriority: the priority
    const char* name;       // the game's own name for the node
};

class Thread;
class Controller;

// one node being run: made when the thread enters it, gone when it leaves
class Behavior
{
public:
    virtual ~Behavior() {}
    virtual void Enter(Thread&) {}
    virtual void Update(Thread& t);  // up again
    virtual void Abort(Thread& t);   // up again
    virtual void Exit(Thread&) {}
};

struct Host
{
    virtual ~Host() {}
    virtual float Eval(int expr) = 0;
    virtual double Now() = 0;
    virtual float Random() = 0;                 // BSRandom::Float0To1
    virtual unsigned RandomBelow(unsigned n) = 0;  // BSRandom::UnsignedInt
    virtual Behavior* Leaf(int leaf, const Node& n) = 0;
    virtual int Link(int root) { return root; }  // a style may put another tree in one's place (UpdateCurrentCombatStyle 0x14089ea60)
    virtual void ContextEnter(int, Thread&) {}   // may fail the thread: then its children don't run
    virtual void ContextUpdate(int, Thread&) {}  // may abort the thread: then the context fails
    virtual void ContextExit(int, Thread&) {}
};

// how a thread stands
enum Status { kSucceeded, kFailed, kAborted };
enum State { kAscending, kUpdating, kDescending, kRestarting };
enum { kPaused = 1, kSuspended = 2, kContextUpdated = 4, kContextAborted = 8 };

class Thread
{
public:
    Thread(Controller& c, Thread* parent);  // 0x1410c7710
    ~Thread();                              // 0x1410c7810

    void Ascend();                          // 0x1410c7be0
    void AscendTo(int node);                // 0x1410c7c10
    void Descend(int child);                // 0x1410c7c40
    void DescendTo(int node);               // 0x1410c7c80
    void Restart();                         // 0x1410c7cb0
    bool Ascending() const;                 // 0x1410c7d20: here from one of its children
    void SetFailed(bool f) { if (status <= kFailed) status = f ? kFailed : kSucceeded; }  // 0x1410c7fd0
    void Pause() { flags |= kPaused; }
    void Resume();                          // 0x1410c7de0
    void Abort();                           // 0x1410c7e40
    void SetAborted();                      // 0x1410c8190
    void Suspend();                         // 0x1410c7ec0
    void Unsuspend();                       // 0x1410c7f30
    bool CheckParent(const Thread* t) const;   // 0x1410c7d50: t is above it
    bool CheckRelated(const Thread* t) const { return CheckParent(t) || t->CheckParent(this) || t == this; }  // 0x1410c7d80
    bool StartUpdate();                     // 0x1410c7930
    bool Update();                          // 0x1410c79f0
    Thread* Spawn(int child, bool add);     // CombatBehavior::CreateChildThread 0x1410bf070
    void Start(int child, bool add, int node);  // StartChildThread 0x1410bf170

    const Node& N(int i) const;
    int Kids(int node) const;
    int Kid(int node, int i) const;

    struct Frame
    {
        int node;
        Behavior* b;
    };
    Controller& c;
    Thread* parent;
    std::vector<Thread*> kids;
    std::vector<Frame> stack;
    int cur = -1, prev = -1, status = kSucceeded, state = kUpdating;
    unsigned flags = 0, id;
    Thread* contextThread = nullptr;
    int context = -1;
};

// CombatBehaviorResource: a lock threads ask for by priority
class Resource
{
public:
    bool Acquire(Thread* t, unsigned priority, bool interrupt);  // 0x1410c5940
    void Release(Thread* t);                                     // 0x1410c5a90
    unsigned ChangePriority(const Thread& t, unsigned priority);  // 0x1410c5da0
    void ClearOwner(Thread* t);                                  // 0x1410c5e80
    bool Reset(Thread* t);                                       // 0x1410c5c40
    void FinishReset(Thread* t);                                 // 0x1410c5cd0
    void Forget(Thread* t);  // ours: a thread that is gone
    struct Request
    {
        unsigned priority;
        Thread* t;
    };
    std::vector<Request> requests;
    std::vector<Thread*> interrupted;
    Thread* owner = nullptr;
};

class Controller
{
public:
    Controller(const Node* nodes, Host& h, int resources) : nodes(nodes), h(h), res(resources) {}
    ~Controller() { Stop(); }
    void Start(int root);        // 0x1410bf710
    void Update();               // 0x1410bf7e0
    void Stop();                 // Abort 0x1410bfa50: every node leaves by its Abort and Exit
    void Fire(int event);        // an event: whoever waits for it goes on
    void Queue(Thread* t);       // 0x1410bff20
    void Add(Thread* t);         // 0x1410bfc60
    void Add(const std::vector<Thread*>& v);  // 0x1410bfd60
    void Forget(Thread* t);
    void ContextUpdate(Thread* t, int what)
    {
        Thread* was = now;
        now = t;
        h.ContextUpdate(what, *t);
        now = was;
    }
    bool Running() const { return main && main->cur >= 0; }

    const Node* nodes;
    Host& h;
    std::vector<Resource> res;
    int spun = -1, spins = 0;  // the node of the last update cut short, and how many
    std::vector<Thread*> threads, queue;
    Thread* main = nullptr, *now = nullptr;
    int root = -1;
    unsigned nextId = 0;

private:
    void Run(Thread* t);         // UpdateThread 0x1410bf9c0
    void Drain();
};

// ---------------------------------------------------------------------------------------------------
inline void Behavior::Update(Thread& t) { t.Ascend(); }
inline void Behavior::Abort(Thread& t) { t.Ascend(); }

inline const Node& Thread::N(int i) const { return c.nodes[i]; }
inline int Thread::Kids(int node) const
{
    int n = 0;
    for (int k = N(node).kid; k >= 0; k = N(k).next)
        ++n;
    return n;
}
inline int Thread::Kid(int node, int i) const
{
    int k = N(node).kid;
    while (i-- > 0 && k >= 0)
        k = N(k).next;
    return k;
}
inline Thread::Thread(Controller& c, Thread* p) : c(c), parent(p), id(++c.nextId)
{
    if (p)
    {
        p->kids.push_back(this);
        contextThread = p->contextThread;
        context = p->context;
    }
}
inline Thread::~Thread()
{
    while (!stack.empty())
    {
        delete stack.back().b;
        stack.pop_back();
    }
    if (parent)
        parent->kids.erase(std::remove(parent->kids.begin(), parent->kids.end(), this), parent->kids.end());
    for (Thread* k : kids)
        k->parent = nullptr;
    c.Forget(this);
}
inline void Thread::Ascend()
{
    if (cur < 0)
        return;
    prev = cur;
    state = kAscending;
    cur = N(cur).parent;
}
inline void Thread::AscendTo(int node)
{
    prev = cur;
    state = kAscending;
    cur = node;
}
inline void Thread::Descend(int child)
{
    if (cur >= 0)
        DescendTo(Kid(cur, child));
}
inline void Thread::DescendTo(int node)
{
    prev = cur;
    cur = node;
    state = kDescending;
}
inline void Thread::Restart()
{
    Ascend();
    state = kRestarting;
}
inline bool Thread::Ascending() const { return cur >= 0 && prev >= 0 && N(prev).parent == cur; }
inline void Thread::Resume()
{
    if ((flags & kPaused) || c.now != this)
    {
        flags &= ~kPaused;
        if (!(flags & kSuspended))
            c.Queue(this);
    }
}
inline void Thread::SetAborted()
{
    status = kAborted;
    for (Thread* k : kids)
        k->SetAborted();
}
inline void Thread::Abort()
{
    if (status != kAborted)
        SetAborted();
    Resume();
}
inline void Thread::Suspend()
{
    flags |= kSuspended;
    for (Thread* k : kids)
        k->Suspend();
}
inline void Thread::Unsuspend()
{
    if (parent && (parent->flags & kSuspended))
        return;
    flags &= ~kSuspended;
    for (Thread* k : kids)
        k->Unsuspend();
    if (!(flags & kPaused))
        c.Queue(this);
}
inline bool Thread::CheckParent(const Thread* t) const
{
    const Thread* p = parent;
    while (p && p != t)
        p = p->parent;
    return p == t;
}
inline bool Thread::StartUpdate()
{
    bool run = !(flags & (kPaused | kSuspended));
    flags &= ~kContextUpdated;
    if (run && contextThread && !(contextThread->flags & kContextUpdated) && contextThread->status != kAborted)
    {
        c.ContextUpdate(contextThread, context);
        contextThread->flags |= contextThread->status == kAborted ? kContextUpdated | kContextAborted : kContextUpdated;
    }
    return run;
}

// ---- the nodes
class RootBehavior : public Behavior  // 0x1410cbd40, 0x1410cbda0
{
    int back = -1;
    void Enter(Thread& t) override
    {
        back = t.prev;
        t.Descend(0);
    }
    void Update(Thread& t) override { t.AscendTo(back); }
    void Abort(Thread& t) override { t.AscendTo(back); }
};
class LinkBehavior : public Behavior  // 0x1410cbec0
{
    void Enter(Thread& t) override
    {
        int r = t.N(t.cur).what;
        if (r >= 0)
            t.DescendTo(t.c.h.Link(r));
        else  // a tree nobody here has (flight, magic)
        {
            t.SetFailed(true);
            t.Ascend();
        }
    }
};
class IfBehavior : public Behavior  // CombatBehaviorTreeConditionalNode::Enter 0x14086ed90
{
    void Enter(Thread& t) override
    {
        const Node& n = t.N(t.cur);
        if (t.c.h.Eval(n.expr) != 0.f)
            t.Descend(0);
        else
        {
            if (n.flags & 1)
                t.status = kFailed;
            t.Ascend();
        }
    }
};
class SequenceBehavior : public Behavior  // 0x1410c3680, 0x1410c36b0
{
    int i = 0;
    void Enter(Thread& t) override { t.Descend(i); }
    void Update(Thread& t) override
    {
        ++i;
        if (t.status != kFailed && i < t.Kids(t.cur))
            t.Descend(i);
        else
            t.Ascend();
    }
};
class LoopBehavior : public Behavior  // 0x1410c40e0
{
    int i = 0;
    void Enter(Thread& t) override { t.Descend(i); }
    void Update(Thread& t) override
    {
        if (t.status == kFailed)
        {
            t.Ascend();
            return;
        }
        int n = t.Kids(t.cur);
        if (++i >= n && n)
            i %= n;
        t.Descend(i);
    }
};
inline float Number(Thread& t)
{
    const Node& n = t.N(t.cur);
    return n.expr >= 0 ? t.c.h.Eval(n.expr) : n.num;
}
struct Timer
{
    double start = -FLT_MAX;
    float length = -FLT_MAX;
    void Set(Thread& t, float s) { start = t.c.h.Now(), length = s; }
    bool Over(Thread& t) const { return (float)(t.c.h.Now() - start) >= length; }
};
class RepeatBehavior : public Behavior  // 0x1410c4df0; made with 0.001 s and both flags unless the tree says otherwise
{
    Timer w;
    void Enter(Thread& t) override { t.Descend(0); }
    void Update(Thread& t) override
    {
        if (w.length > -FLT_MAX)
        {
            if (w.Over(t))
            {
                w = Timer();
                t.Descend(0);
            }
            return;
        }
        bool failed = t.status == kFailed;
        unsigned flags = t.N(t.cur).flags;
        float wait = t.N(t.cur).num;
        if (!((failed && (flags & 2)) || (!failed && (flags & 1))))
        {
            t.Ascend();
            return;
        }
        t.SetFailed(false);
        if (wait > 0.f)
            w.Set(t, wait);
        else
            t.Descend(0);
    }
};
// which child: -1 none
inline int NextChild(Thread& t, int i) { return i + 1 >= t.Kids(t.cur) ? -1 : i + 1; }  // 0x1410c38b0
inline int FirstTrue(Thread& t, int node)                                             // 0x1410c3f50
{
    int i = 0;
    for (int k = t.N(node).kid; k >= 0; k = t.N(k).next, ++i)
        if (t.c.h.Eval(t.N(k).value) != 0.f)
            return i;
    return -1;
}
inline int RandomChance(Thread& t, unsigned& used)  // 0x1410c3970
{
    std::vector<int> ok;
    int i = 0;
    for (int k = t.N(t.cur).kid; k >= 0; k = t.N(k).next, ++i)
        if (!(used & (1u << i)))
        {
            float chance = t.c.h.Eval(t.N(k).value);
            if (!(t.c.h.Random() > chance))
                ok.push_back(i);
        }
    if (ok.empty())
        return -1;
    int r = ok[t.c.h.RandomBelow((unsigned)ok.size())];
    used |= 1u << r;
    return r;
}
class SelectBehavior : public Behavior  // CombatBehaviorChildSelector<...>::Enter
{
    void Enter(Thread& t) override
    {
        const Node& n = t.N(t.cur);
        int i = -1;
        unsigned used = 0;
        if (n.kind == kSelectFirstTrue)
            i = FirstTrue(t, t.cur);
        else if (n.kind == kSelectIndex)  // 0x1410c3fe0
            i = (int)t.c.h.Eval(n.value);
        else if (n.kind == kSelectRandomChance)
            i = RandomChance(t, used);
        else if (n.kind == kSelectRandomChoice)  // 0x1410c4040
        {
            float v = t.c.h.Eval(n.value);
            i = v >= t.c.h.Random();
        }
        else  // by value 0x1410c3e10
        {
            float v = t.c.h.Eval(n.value);
            int j = 0;
            for (int k = n.kid; k >= 0 && i < 0; k = t.N(k).next, ++j)
                if (t.c.h.Eval(t.N(k).value) == v)
                    i = j;
        }
        if (i >= 0 && i < t.Kids(t.cur))
            t.Descend(i);
        else
        {
            t.SetFailed(true);
            t.Ascend();
        }
    }
};
class FallbackBehavior : public Behavior  // 0x14086ed10, 0x14087f010; loop 0x140899400; immediate 0x1410f1300; random 0x1411d0270
{
    int i = -1;
    unsigned used = 0;
    Timer moment;
    void Next(Thread& t)
    {
        i = t.N(t.cur).kind == kFallbackRandom ? RandomChance(t, used) : NextChild(t, i);
        if (i >= 0)
            t.Descend(i);
        else
        {
            t.SetFailed(true);
            t.Ascend();
        }
    }
    void Enter(Thread& t) override
    {
        moment.Set(t, 0.f);
        Next(t);
    }
    void Update(Thread& t) override
    {
        int kind = t.N(t.cur).kind;
        if (t.status == kFailed)
        {
            if (kind == kImmediateFallback && !((float)(moment.length + moment.start - t.c.h.Now()) >= 0.f))
            {
                t.Ascend();
                return;
            }
            t.SetFailed(false);
            Next(t);
        }
        else if (kind == kLoopFallback)
            t.Restart();
        else
            t.Ascend();
    }
};
class DynamicSelectBehavior : public Behavior  // 0x14086ec80, 0x14087eef0, 0x1408686e0
{
    int i = -1;
    Thread* child = nullptr;
    Timer again;
    float every = 0.f;

public:
    ~DynamicSelectBehavior() { delete child; }

private:
    void Enter(Thread& t) override
    {
        every = Number(t);
        again.Set(t, every);
        i = FirstTrue(t, t.cur);
        if (i >= 0)
            child = t.Spawn(i, true);
        else
        {
            t.SetFailed(true);
            t.Ascend();
        }
    }
    void Update(Thread& t) override
    {
        if (child->cur < 0)
        {
            if (child->status == kAborted)
            {
                if (i >= 0)
                {
                    child->Start(i, true, t.cur);
                    again.Set(t, every);
                }
                else
                {
                    t.SetFailed(true);
                    t.Ascend();
                }
                return;
            }
            if (child->status == kFailed)
                t.SetFailed(true);
            t.Ascend();
            return;
        }
        if (again.Over(t))
        {
            if (child->status == kAborted)
                return;
            int s = FirstTrue(t, t.cur);
            if (s != i)
            {
                i = s;
                child->Abort();
                t.Pause();
            }
            else
                again.Set(t, every);
        }
    }
    void Abort(Thread& t) override
    {
        if (!child || child->cur < 0)
            t.Ascend();
        else
        {
            child->Abort();
            t.Pause();
        }
    }
};
class DynamicIfBehavior : public Behavior  // 0x1410c4a90, 0x1410c4b10, 0x1410c4c10
{
    Thread* child = nullptr;
    Timer again;
    float every = 0.f;

public:
    ~DynamicIfBehavior() { delete child; }

private:
    void Enter(Thread& t) override
    {
        every = Number(t);
        again.Set(t, every);
        if (t.c.h.Eval(t.N(t.cur).value) != 0.f)
            child = t.Spawn(0, true);
        else
        {
            t.SetFailed(true);
            t.Ascend();
        }
    }
    void Update(Thread& t) override
    {
        if (child->cur < 0)
        {
            if (child->status != kSucceeded)
                t.SetFailed(true);
            t.Ascend();
            return;
        }
        if (again.Over(t))
        {
            if (t.c.h.Eval(t.N(t.cur).value) == 0.f)
            {
                child->Abort();
                t.Pause();
            }
            again.Set(t, every);
        }
    }
    void Abort(Thread& t) override
    {
        if (!child || child->cur < 0)
            t.Ascend();
        else
        {
            child->Abort();
            t.Pause();
        }
    }
};
class ParallelBehavior : public Behavior  // 0x1410c4200, 0x1410c4330, 0x1410c4520; spawn 0x1410c4850
{
    std::vector<Thread*> v;
    bool stopping = false;
    bool all = false;  // flag 1

public:
    ~ParallelBehavior()
    {
        for (Thread* k : v)
            delete k;
    }

private:
    void Enter(Thread& t) override
    {
        const Node& n = t.N(t.cur);
        all = n.flags & 1;
        int copies = n.kind == kSpawnParallel ? (int)Number(t) : 1, k = t.Kids(t.cur);
        for (int i = 0; i < copies; ++i)
            for (int j = 0; j < k; ++j)
                v.push_back(t.Spawn(j, false));
        t.c.Add(v);
        t.Pause();
    }
    void Reap(Thread& t, bool fail)
    {
        for (size_t i = 0; i < v.size();)
            if (v[i]->cur < 0)
            {
                if (fail && v[i]->status == kFailed)
                    t.SetFailed(true);
                delete v[i];
                v.erase(v.begin() + i);
            }
            else
                ++i;
    }
    void StopAll()
    {
        stopping = true;
        for (int i = (int)v.size() - 1; i >= 0; --i)
            v[i]->Abort();
    }
    void Update(Thread& t) override
    {
        Reap(t, true);
        if (v.empty())
            t.Ascend();
        else
        {
            if (!stopping && (t.status == kFailed || !all))
                StopAll();
            t.Pause();
        }
    }
    void Abort(Thread& t) override
    {
        Reap(t, false);
        if (v.empty())
            t.Ascend();
        else if (!stopping)
        {
            StopAll();
            t.Pause();
        }
    }
};
class WaitEventBehavior : public Behavior  // 0x1410ec900, 0x1410f14d0
{
public:
    bool waiting = false;

private:
    unsigned flags = 3;
    void Enter(Thread& t) override
    {
        waiting = true;
        t.Pause();
    }
    void Update(Thread& t) override
    {
        if (!t.Ascending())
        {
            t.Descend(0);
            return;
        }
        bool ok = t.status == kSucceeded;
        if ((ok && (flags & 2)) || (!ok && (flags & 1)))
        {
            t.SetFailed(false);
            waiting = true;
            t.Pause();
        }
        else
            t.Ascend();
    }
};
class WaitForBehavior : public Behavior  // 0x1410c4fd0
{
    void Update(Thread& t) override
    {
        if (t.c.h.Eval(t.N(t.cur).value) != 0.f)
            t.Ascend();
    }
};
class AcquireBehavior : public Behavior  // 0x1410c63f0 on
{
    Thread* child = nullptr;

public:
    ~AcquireBehavior() { delete child; }

private:
    Resource& R(Thread& t) { return t.c.res[t.N(t.cur).what]; }
    void Enter(Thread& t) override
    {
        const Node& n = t.N(t.cur);
        if (R(t).Acquire(&t, (unsigned)n.num, n.flags & 1))
            return;
        if (!(n.flags & 1) && (!(n.flags & 2) || R(t).owner == &t))
            t.Pause();
        else
        {
            t.SetFailed(true);
            t.Ascend();
        }
    }
    void Update(Thread& t) override
    {
        const Node& n = t.N(t.cur);
        Resource& r = R(t);
        if (child)
        {
            if (child->status != kAborted)
            {
                if (child->status == kFailed)
                    t.SetFailed(true);
                t.Ascend();
                return;
            }
            r.ClearOwner(child);
            delete child;
            child = nullptr;
            if (n.flags & 5)
            {
                t.SetFailed(true);
                t.Ascend();
                return;
            }
        }
        else
        {
            child = t.Spawn(0, true);
            if (!r.owner || !child->CheckParent(r.owner))
                r.owner = child;
        }
        t.Pause();
    }
    void Exit(Thread& t) override { t.c.res[t.N(t.prev).what].Release(&t); }
    void Abort(Thread& t) override
    {
        if (child && child->cur >= 0)
        {
            child->Abort();
            t.Pause();
        }
        else
            t.Ascend();
    }
};
class ChangePriorityBehavior : public Behavior  // 0x1410c6a60, 0x1410c6ae0
{
    unsigned old = 0;
    void Enter(Thread& t) override
    {
        const Node& n = t.N(t.cur);
        old = t.c.res[n.what].ChangePriority(t, (unsigned)n.num);
        if (old)
            t.Descend(0);
        else
        {
            t.SetFailed(true);
            t.Ascend();
        }
    }
    void Exit(Thread& t) override
    {
        if (old)
            t.c.res[t.N(t.prev).what].ChangePriority(t, old);
    }
};
class ResetResourceBehavior : public Behavior  // 0x1410c68b0, 0x1410c6930
{
    void Enter(Thread& t) override
    {
        if (!t.c.res[t.N(t.cur).what].Reset(&t))
            t.Pause();
    }
    void Exit(Thread& t) override { t.c.res[t.N(t.prev).what].FinishReset(&t); }
};
class IdleBehavior : public Behavior  // 0x1410c5090
{
    Timer w;
    void Enter(Thread& t) override { w.Set(t, Number(t)); }
    void Update(Thread& t) override
    {
        if (w.Over(t))
            t.Ascend();
    }
};
class ForceBehavior : public Behavior  // 0x14086fa30, 0x141149480; ignore failure 0x1411d6be0
{
    void Enter(Thread& t) override
    {
        int k = t.N(t.cur).kind;
        if (k == kIgnoreFailure)
        {
            t.Descend(0);
            return;
        }
        t.SetFailed(k == kForceFail);
        t.Ascend();
    }
    void Update(Thread& t) override
    {
        t.SetFailed(false);
        t.Ascend();
    }
};
class CallBehavior : public Behavior  // CombatBehaviorTreeNodeExecuteFunction, EvaluateFunction, UpdateFunction
{
    void Enter(Thread& t) override
    {
        const Node& n = t.N(t.cur);
        if (n.kind == kEvalEach)
            return;
        float v = t.c.h.Eval(n.expr);
        if (n.kind == kEval && v == 0.f)
            t.status = kFailed;
        t.Ascend();
    }
    void Update(Thread& t) override  // 0x1411b97a0: asks every update, done when it says yes
    {
        if (t.c.h.Eval(t.N(t.cur).expr) != 0.f)
            t.Ascend();
    }
};
class ContextBehavior : public Behavior  // CombatBehaviorTreeCreateContextNode
{
    Thread* was = nullptr;
    int wasContext = -1;
    void Enter(Thread& t) override
    {
        const Node& n = t.N(t.cur);
        was = t.contextThread;
        wasContext = t.context;
        t.contextThread = &t;
        t.context = n.what;
        t.c.h.ContextEnter(n.what, t);
        if (t.status != kFailed)
            t.Descend(0);
    }
    void Abort(Thread& t) override  // CombatBehaviorContext<...>::Abort 0x1410ea9e0: its own update stopped it, nobody above did
    {
        if (t.status == kAborted && (t.flags & kContextAborted) && (!t.parent || t.parent->status != kAborted))
        {
            t.status = kSucceeded;
            t.flags &= ~kContextAborted;
        }
        t.SetFailed(true);  // Fail 0x1410ece40
        t.Ascend();
    }
    void Exit(Thread& t) override
    {
        t.c.h.ContextExit(t.context, t);
        t.contextThread = was;
        t.context = wasContext;
    }
};

inline Behavior* Make(Controller& c, const Node& n)
{
    switch (n.kind)
    {
    case kRoot: return new RootBehavior;
    case kLink: return new LinkBehavior;
    case kIf: return new IfBehavior;
    case kSequence: return new SequenceBehavior;
    case kLoop: return new LoopBehavior;
    case kRepeat: return new RepeatBehavior;
    case kFallback:
    case kFallbackRandom:
    case kLoopFallback:
    case kImmediateFallback: return new FallbackBehavior;
    case kSelectFirstTrue:
    case kSelectIndex:
    case kSelectValue:
    case kSelectRandomChance:
    case kSelectRandomChoice: return new SelectBehavior;
    case kDynamicSelect: return new DynamicSelectBehavior;
    case kDynamicIf: return new DynamicIfBehavior;
    case kParallel:
    case kSpawnParallel: return new ParallelBehavior;
    case kWaitEvent: return new WaitEventBehavior;
    case kWaitFor: return new WaitForBehavior;
    case kAcquire: return new AcquireBehavior;
    case kChangePriority: return new ChangePriorityBehavior;
    case kResetResource: return new ResetResourceBehavior;
    case kIdle: return new IdleBehavior;
    case kForceFail:
    case kForceSuccess:
    case kIgnoreFailure: return new ForceBehavior;
    case kDo:
    case kEval:
    case kEvalEach: return new CallBehavior;
    case kContext: return new ContextBehavior;
    default: return c.h.Leaf(n.what, n);
    }
}

inline bool Thread::Update()
{
    if (state == kDescending && status != kAborted)
    {
        stack.push_back({cur, Make(c, N(cur))});
        state = kUpdating;
        stack.back().b->Enter(*this);
    }
    // cur < 0: finished, and queued again by Unsuspend. Fallout 4 reads a null node here and crashes; we step over it.
    if (state == kUpdating && !(flags & (kPaused | kSuspended)) && cur >= 0 && !stack.empty())
    {
        if (status != kAborted)
            stack.back().b->Update(*this);
        else
            stack.back().b->Abort(*this);
    }
    bool restarting = state == kRestarting;
    if (state == kAscending || restarting)
    {
        state = kUpdating;
        Behavior* b = stack.back().b;
        b->Exit(*this);
        delete b;
        stack.pop_back();
        if (restarting)
        {
            int again = prev;
            state = kDescending;
            prev = cur;
            cur = again;
        }
    }
    else if (state == kDescending && status == kAborted)
    {
        Ascend();
        state = kUpdating;
    }
    else if (state == kUpdating)
        prev = cur;
    if (stack.empty() && !restarting)
    {
        cur = -1;
        if (parent)
            parent->Resume();
    }
    return cur == prev || cur < 0 || restarting;
}
inline Thread* Thread::Spawn(int child, bool add)
{
    Thread* t = new Thread(c, this);
    t->Start(child, add, cur);
    return t;
}
inline void Thread::Start(int child, bool add, int node)
{
    status = kSucceeded;
    DescendTo(Kid(node, child));
    prev = node;
    if (add)
        c.Add(this);
}

// ---- the locks
inline bool Resource::Acquire(Thread* t, unsigned priority, bool interrupt)
{
    int at = -1, low = 0, n = (int)requests.size(), high = n - 1;
    while (low <= high && at < 0)
    {
        int mid = low + ((high - low) >> 1);
        if (requests[mid].priority > priority)
            high = mid - 1;
        else if (requests[mid].priority == priority)
            at = mid;
        else
            low = mid + 1;
    }
    requests.insert(requests.begin() + (at < 0 ? low : at), {priority, t});
    if (owner && (t == owner || t->CheckParent(owner)))
        return true;
    if (requests.back().t == t)
    {
        if (!owner)
            return true;
        if (!interrupt)
            owner->Abort();
        else
        {
            owner->Suspend();
            interrupted.push_back(owner);
            return true;
        }
    }
    return false;
}
inline void Resource::Release(Thread* t)
{
    for (size_t i = 0; i < requests.size(); ++i)
        if (requests[i].t == t)
        {
            requests.erase(requests.begin() + i);
            break;
        }
    if (owner && owner->parent == t)
        ClearOwner(owner);
    else if (owner && !requests.empty() && owner->status != kAborted && (owner == t || t->CheckParent(owner)))
    {
        if (!requests.back().t->CheckRelated(owner))
            owner->Abort();
    }
}
inline unsigned Resource::ChangePriority(const Thread& t, unsigned priority)
{
    size_t n = requests.size();
    if (!n || !t.CheckParent(requests[n - 1].t) || !(n == 1 || requests[n - 2].priority <= priority))
        return 0;
    unsigned old = requests[n - 1].priority;
    requests[n - 1].priority = priority;
    return old;
}
inline void Resource::ClearOwner(Thread* t)
{
    if (t != owner)
        return;
    owner = nullptr;
    if (requests.empty())
        return;
    Thread* top = requests.back().t;
    if (!interrupted.empty())
    {
        owner = interrupted.back();
        owner->Unsuspend();
        if (!owner->CheckRelated(top))
            owner->Abort();
        interrupted.pop_back();
    }
    else
        top->Resume();
}
inline bool Resource::Reset(Thread* t)
{
    requests.push_back({0xffffffffu, t});  // on top of everyone, until FinishReset
    bool idle = interrupted.empty();
    ClearOwner(owner);
    return idle;
}
inline void Resource::FinishReset(Thread* t)  // 0x1410c5cd0
{
    for (size_t i = 0; i < requests.size(); ++i)
        if (requests[i].t == t)
        {
            requests.erase(requests.begin() + i);
            break;
        }
    if (!owner && !requests.empty() && !requests.back().t->kids.empty())
        owner = requests.back().t->kids[0];
}
inline void Resource::Forget(Thread* t)
{
    for (size_t i = 0; i < requests.size();)
        if (requests[i].t == t)
            requests.erase(requests.begin() + i);
        else
            ++i;
    interrupted.erase(std::remove(interrupted.begin(), interrupted.end(), t), interrupted.end());
    if (owner == t)
        owner = nullptr;
}

// ---- the controller
inline void Controller::Queue(Thread* t)
{
    if (!now)
        return;
    auto i = std::find(queue.begin(), queue.end(), t);
    if (i != queue.end())
        queue.erase(i);
    queue.push_back(t);
}
inline void Controller::Add(Thread* t)
{
    size_t n = threads.size(), at = n;
    if (now)
        for (size_t i = 0; i < n; ++i)
            if (threads[i] == now)
            {
                at = i + 1;
                break;
            }
    threads.insert(threads.begin() + at, t);
    Queue(t);
}
inline void Controller::Add(const std::vector<Thread*>& v)
{
    size_t n = threads.size(), at = n;
    if (now)
        for (size_t i = 0; i < n; ++i)
            if (threads[i] == now)
            {
                at = i + 1;
                break;
            }
    threads.insert(threads.begin() + at, v.begin(), v.end());
    for (size_t i = v.size(); i-- > 0;)
        Queue(v[i]);
}
inline void Controller::Forget(Thread* t)
{
    threads.erase(std::remove(threads.begin(), threads.end(), t), threads.end());
    queue.erase(std::remove(queue.begin(), queue.end(), t), queue.end());
    for (Resource& r : res)
        r.Forget(t);
}
inline void Controller::Start(int r)
{
    root = r;
    if (!main)
    {
        main = new Thread(*this, nullptr);
    }
    main->status = kSucceeded;
    main->flags = 0;
    main->DescendTo(r);
    main->prev = -1;
    Add(main);
}
const int kMostSteps = 500;
inline void Controller::Run(Thread* t)
{
    if (!t->StartUpdate())
        return;
    Thread* was = now;
    now = t;
    for (int steps = 0; !t->Update();)
        if (++steps > kMostSteps && t->cur >= 0)
        {
            if (t->cur != spun)
                spun = t->cur, ++spins;
            break;  // leaves that all answer at once: F4's never do; ours go on next frame instead of hanging the game
        }
    if (t->cur < 0)
        threads.erase(std::remove(threads.begin(), threads.end(), t), threads.end());
    now = was;
}
inline void Controller::Drain()
{
    for (int runs = 0; !queue.empty(); ++runs)
    {
        Thread* t = queue.back();
        queue.pop_back();
        if (runs > kMostSteps)  // threads waking each other without end: the same rule as in Run
        {
            if (t->cur >= 0)
                spun = t->cur, ++spins;
            queue.clear();
            break;
        }
        Run(t);
    }
}
inline void Controller::Update()
{
    for (size_t i = threads.size(); i-- > 0;)
        queue.push_back(threads[i]);
    Drain();
    if (main && main->cur < 0 && root >= 0)
        Start(root);
}
inline void Controller::Stop()
{
    if (!main)
        return;
    if (main->cur >= 0)
    {
        queue.push_back(main);
        main->Abort();
        Drain();
    }
    delete main;
    main = nullptr;
    root = -1;
}
inline void Controller::Fire(int event)
{
    std::vector<Thread*> v = threads;
    for (Thread* t : v)
        if (t->cur >= 0 && !t->stack.empty() && nodes[t->stack.back().node].kind == kWaitEvent && nodes[t->stack.back().node].what == event)
        {
            WaitEventBehavior* b = static_cast<WaitEventBehavior*>(t->stack.back().b);
            if (b->waiting)
            {
                b->waiting = false;
                Thread* was = now;  // AutoSetCurrentCombatBehaviorThread: so the thread is queued, and runs once more in the next update
                now = t;
                t->Resume();
                now = was;
            }
        }
}
}  // namespace f4
